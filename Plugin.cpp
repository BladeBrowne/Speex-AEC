#include <juce_audio_utils/juce_audio_utils.h>
#include <speex/speex_echo.h>
#include <speex/speex_preprocess.h>
#include <vector>
#include <cmath>
class AEC final : public juce::AudioProcessor {
 using AP=juce::AudioProcessorValueTreeState;
 AP params;
 SpeexEchoState* echo=nullptr;
 SpeexPreprocessState* pre=nullptr;
 std::vector<spx_int16_t> mic,ref,out;
 std::vector<float> dry,delay;
 int n=0,pos=0,dp=0,rate=48000;
 bool hadRef=false;
 static AP::ParameterLayout layout(){
 AP::ParameterLayout l;
 l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"mix",1},"Cancellation",0.f,1.f,1.f));
 l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"delay",1},"Reference delay ms",0.f,250.f,0.f));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"residual",1},"Residual suppression",true));
 l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"delta",1},"Delta monitor",false));
 return l;
 }
 float p(const char* id){return params.getRawParameterValue(id)->load();}
 static spx_int16_t pcm(float x){return (spx_int16_t)std::lrint(juce::jlimit(-1.f,0.999969f,x)*32768.f);}
 public:
 AEC():AudioProcessor(BusesProperties().withInput("Microphone",juce::AudioChannelSet::mono(),true).withOutput("Output",juce::AudioChannelSet::mono(),true).withInput("Reference",juce::AudioChannelSet::stereo(),true)),params(*this,nullptr,"AEC",layout()){}
 ~AEC() override {releaseResources();}
 const juce::String getName() const override{return "Speex AEC";}
 bool isBusesLayoutSupported(const BusesLayout& l) const override{
 auto a=l.getMainInputChannelSet(),b=l.getMainOutputChannelSet(),s=l.getChannelSet(true,1);
 return a==b && (a==juce::AudioChannelSet::mono()||a==juce::AudioChannelSet::stereo()) && (s.isDisabled()||s==juce::AudioChannelSet::mono()||s==juce::AudioChannelSet::stereo());
 }
 void prepareToPlay(double sr,int) override{
 releaseResources();rate=(int)sr;n=juce::jmax(1,rate/50);pos=dp=0;hadRef=false;
 mic.assign(n,0);ref.assign(n,0);out.assign(n,0);dry.assign(n,0);delay.assign(rate/4+2,0);
 echo=speex_echo_state_init(n,rate/4);speex_echo_ctl(echo,SPEEX_ECHO_SET_SAMPLING_RATE,&rate);
 pre=speex_preprocess_state_init(n,rate);speex_preprocess_ctl(pre,SPEEX_PREPROCESS_SET_ECHO_STATE,echo);
 int off=0;speex_preprocess_ctl(pre,SPEEX_PREPROCESS_SET_AGC,&off);speex_preprocess_ctl(pre,SPEEX_PREPROCESS_SET_DENOISE,&off);
 setLatencySamples(n);
 }
 void releaseResources() override{if(pre)speex_preprocess_state_destroy(pre);if(echo)speex_echo_state_destroy(echo);pre=nullptr;echo=nullptr;}
 void reset() override{if(echo)speex_echo_state_reset(echo);std::fill(out.begin(),out.end(),0);std::fill(dry.begin(),dry.end(),0);std::fill(delay.begin(),delay.end(),0);pos=dp=0;}
 void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&) override{
 juce::ScopedNoDenormals guard;if(!echo)return;
 auto m=getBusBuffer(b,true,0);auto s=getBusBuffer(b,true,1);auto o=getBusBuffer(b,false,0);
 bool active=s.getNumChannels()>0;
 if(active!=hadRef){reset();hadRef=active;}
 float mix=p("mix");bool delta=p("delta")>0.5f,res=p("residual")>0.5f;
 int d=juce::jlimit(0,(int)delay.size()-1,(int)(p("delay")*rate/1000));
 for(int i=0;i<b.getNumSamples();++i){
 float x=0,r=0;for(int c=0;c<m.getNumChannels();++c)x+=m.getSample(c,i);x/=m.getNumChannels();
 for(int c=0;c<s.getNumChannels();++c)r+=s.getSample(c,i);if(active)r/=s.getNumChannels();
 delay[dp]=r;r=delay[(dp+(int)delay.size()-d)%(int)delay.size()];dp=(dp+1)%(int)delay.size();
 float clean=active?out[pos]/32768.f:dry[pos];float y=delta?dry[pos]-clean:dry[pos]+mix*(clean-dry[pos]);
 dry[pos]=x;mic[pos]=pcm(x);ref[pos]=pcm(r);
 for(int c=0;c<o.getNumChannels();++c)o.setSample(c,i,y);
 if(++pos==n){pos=0;if(active){speex_echo_cancellation(echo,mic.data(),ref.data(),out.data());if(res)speex_preprocess_run(pre,out.data());}}
 }
 }
 bool hasEditor() const override{return true;}
 juce::AudioProcessorEditor* createEditor() override{return new juce::GenericAudioProcessorEditor(*this);}
 double getTailLengthSeconds() const override{return 0;}
 bool acceptsMidi() const override{return false;}bool producesMidi() const override{return false;}bool isMidiEffect() const override{return false;}
 int getNumPrograms() override{return 1;}int getCurrentProgram() override{return 0;}void setCurrentProgram(int) override{}
 const juce::String getProgramName(int) override{return {};}void changeProgramName(int,const juce::String&) override{}
 void getStateInformation(juce::MemoryBlock& b) override{if(auto x=params.copyState().createXml())copyXmlToBinary(*x,b);}
 void setStateInformation(const void* d,int nbytes) override{if(auto x=getXmlFromBinary(d,nbytes))if(x->hasTagName(params.state.getType()))params.replaceState(juce::ValueTree::fromXml(*x));}
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new AEC();}
