#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

struct Params {
    AudioParameterChoice* sonido;
    AudioParameterFloat *ataque, *cola, *brillo, *drive, *chorus, *eco, *tiempo, *reverb, *ancho, *volumen;
};

struct Sonido : SynthesiserSound {
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

struct Voz : SynthesiserVoice {
    Params& p;
    ADSR env;
    double f = 440, bend = 1, a = 0, b = 0, mod = 0;
    float vel = 0, golpe = 1;
    Voz(Params& pr) : p(pr) {}
    bool canPlaySound(SynthesiserSound*) override { return true; }
    void pitchWheelMoved(int v) override { bend = std::pow(2.0, (v - 8192) / 8192.0 * 2.0 / 12.0); }
    void controllerMoved(int, int) override {}
    void startNote(int n, float v, SynthesiserSound*, int wheel) override {
        f = MidiMessage::getMidiNoteInHertz(n); vel = v; golpe = 1; a = b = mod = 0;
        pitchWheelMoved(wheel);
        env.setSampleRate(getSampleRate());
        env.setParameters({ p.ataque->get(), 1.5f, 0.6f, p.cola->get() });
        env.noteOn();
    }
    void stopNote(float, bool cola) override {
        if (cola) env.noteOff(); else { env.reset(); clearCurrentNote(); }
    }
    static double saw(double x) { return 2.0 * x - 1.0; }
    static void avanzar(double& fase, double inc) { fase += inc; fase -= std::floor(fase); }
    void renderNextBlock(AudioBuffer<float>& out, int ini, int num) override {
        if (!isVoiceActive()) return;
        const int tipo = p.sonido->getIndex();
        const double inc = f * bend / getSampleRate(), tau = MathConstants<double>::twoPi;
        const float caida = (float) std::exp(-1.0 / (0.6 * getSampleRate()));
        for (int i = ini; i < ini + num; ++i) {
            float l, r;
            if (tipo == 0) {        // piano electrico FM
                double m = std::sin(tau * mod) * (0.3 + 1.8 * golpe * vel);
                l = (float) std::sin(tau * a + m);
                r = (float) std::sin(tau * b + m);
            } else if (tipo == 1) { // brass
                l = (float) (saw(a) * 0.4); r = (float) (saw(b) * 0.4);
            } else {                // bajo, una octava abajo
                l = r = (float) (std::sin(tau * a * 1.0) * 0.8 + (a < 0.5 ? 0.2 : -0.2));
            }
            const double oct = tipo == 2 ? 0.5 : 1.0;
            avanzar(a, inc * oct * 0.997); avanzar(b, inc * oct * 1.003); avanzar(mod, inc * oct);
            golpe *= caida;
            const float g = env.getNextSample() * vel * 0.25f;
            out.addSample(0, i, l * g);
            out.addSample(1, i, r * g);
            if (!env.isActive()) { clearCurrentNote(); break; }
        }
    }
};

class CityPop : public AudioProcessor {
public:
    Params p;
    MidiKeyboardState teclado;
    Synthesiser synth;
    Reverb reverb;
    AudioBuffer<float> cho, del;
    int wc = 0, wd = 0;
    double sr = 44100, lfo = 0;
    float lp[2] = { 0, 0 };

    AudioParameterFloat* nuevo(const String& n, float mn, float mx, float def) {
        auto* x = new AudioParameterFloat(ParameterID { n, 1 }, n, mn, mx, def);
        addParameter(x); return x;
    }
    CityPop() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)) {
        p.sonido = new AudioParameterChoice(ParameterID { "Sonido", 1 }, "Sonido",
                                            { "Piano electrico", "Brass", "Bajo" }, 0);
        addParameter(p.sonido);
        p.ataque = nuevo("Ataque", 0.001f, 1.0f, 0.01f);
        p.cola = nuevo("Cola", 0.05f, 3.0f, 0.4f);
        p.brillo = nuevo("Brillo", 500.0f, 16000.0f, 6000.0f);
        p.drive = nuevo("Saturacion", 1.0f, 5.0f, 1.3f);
        p.chorus = nuevo("Chorus", 0.0f, 1.0f, 0.6f);
        p.eco = nuevo("Eco", 0.0f, 0.8f, 0.25f);
        p.tiempo = nuevo("Tiempo de eco", 0.05f, 0.9f, 0.34f);
        p.reverb = nuevo("Reverb", 0.0f, 1.0f, 0.35f);
        p.ancho = nuevo("Ancho estereo", 0.0f, 2.0f, 1.5f);
        p.volumen = nuevo("Volumen", 0.0f, 1.0f, 0.7f);
        for (int i = 0; i < 16; ++i) synth.addVoice(new Voz(p));
        synth.addSound(new Sonido());
    }
    void prepareToPlay(double rate, int) override {
        sr = rate; synth.setCurrentPlaybackSampleRate(rate);
        reverb.setSampleRate(rate); reverb.reset();
        cho.setSize(2, (int) rate); cho.clear();
        del.setSize(2, (int) rate); del.clear();
        wc = wd = 0;
    }
    void releaseResources() override {}
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd;
        buf.clear();
        const int n = buf.getNumSamples(), len = cho.getNumSamples();
        teclado.processNextMidiBuffer(midi, 0, n, true);
        synth.renderNextBlock(buf, midi, 0, n);
        const float k = 1.0f - std::exp(-MathConstants<float>::twoPi * p.brillo->get() / (float) sr);
        const float drive = p.drive->get(), mc = p.chorus->get(), fb = p.eco->get();
        const int dt = jlimit(1, len - 1, (int) (p.tiempo->get() * sr));
        for (int i = 0; i < n; ++i) {
            lfo += 0.7 / sr; lfo -= std::floor(lfo);
            float s[2], eco[2];
            for (int c = 0; c < 2; ++c) {
                float x = std::tanh(buf.getSample(c, i) * drive) / std::sqrt(drive);
                lp[c] += k * (x - lp[c]); x = lp[c];
                cho.setSample(c, wc, x);
                double ms = 12.0 + 4.0 * std::sin(MathConstants<double>::twoPi * (lfo + c * 0.5));
                double pos = wc - ms * 0.001 * sr; if (pos < 0) pos += len;
                int i0 = (int) pos; float fr = (float) (pos - i0);
                float y = cho.getSample(c, i0 % len) * (1 - fr) + cho.getSample(c, (i0 + 1) % len) * fr;
                s[c] = x + y * mc;
                eco[c] = del.getSample(c, (wd - dt + len) % len);
            }
            // eco ping-pong: rebota de un lado al otro
            del.setSample(0, wd, (s[0] + s[1]) * 0.5f * (fb > 0 ? 1.0f : 0.0f) + eco[1] * fb);
            del.setSample(1, wd, eco[0] * fb);
            for (int c = 0; c < 2; ++c) buf.setSample(c, i, s[c] + eco[c] * fb);
            wc = (wc + 1) % len; wd = (wd + 1) % len;
        }
        Reverb::Parameters rp;
        rp.roomSize = 0.75f; rp.damping = 0.4f; rp.width = 1.0f;
        rp.wetLevel = p.reverb->get() * 0.4f; rp.dryLevel = 0.7f;
        reverb.setParameters(rp);
        reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), n);
        const float w = p.ancho->get(), vol = p.volumen->get();
        for (int i = 0; i < n; ++i) {
            float l = buf.getSample(0, i), r = buf.getSample(1, i);
            float m = (l + r) * 0.5f, lado = (l - r) * 0.5f * w;
            buf.setSample(0, i, std::tanh((m + lado) * vol));
            buf.setSample(1, i, std::tanh((m - lado) * vol));
        }
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "CityPop"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& d) override {
        MemoryOutputStream s(d, false);
        for (auto* x : getParameters()) s.writeFloat(x->getValue());
    }
    void setStateInformation(const void* d, int size) override {
        MemoryInputStream s(d, (size_t) size, false);
        for (auto* x : getParameters()) if (!s.isExhausted()) x->setValueNotifyingHost(s.readFloat());
    }
};

struct Editor : AudioProcessorEditor {
    GenericAudioProcessorEditor controles;
    MidiKeyboardComponent teclas;
    Editor(CityPop& c) : AudioProcessorEditor(c), controles(c),
        teclas(c.teclado, MidiKeyboardComponent::horizontalKeyboard) {
        addAndMakeVisible(controles); addAndMakeVisible(teclas);
        setSize(760, 500);
    }
    void resized() override {
        auto r = getLocalBounds();
        teclas.setBounds(r.removeFromBottom(100));
        controles.setBounds(r);
    }
};
AudioProcessorEditor* CityPop::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CityPop(); }
