// SPDX-License-Identifier: GPL-3.0-or-later
#include "story_brain_core.h"
#include "llama.h"
#include <memory>
#include <cstdio>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace {
void quiet(ggml_log_level,const char*,void*){}
struct Model{
    llama_model *model=nullptr;llama_context *ctx=nullptr;
    ~Model(){if(ctx)llama_free(ctx);if(model)llama_model_free(model);llama_backend_free();}
    bool open(const char*path,int threads){
        if(!brain::model_header(path))return false;
        llama_log_set(quiet,nullptr);llama_backend_init();
        auto mp=llama_model_default_params();mp.n_gpu_layers=0;mp.load_mode=LLAMA_LOAD_MODE_MMAP;mp.check_tensors=true;
        model=llama_model_load_from_file(path,mp);
        if(!model||llama_model_has_encoder(model)||!llama_model_has_decoder(model))return false;
        auto cp=llama_context_default_params();
        int train=llama_model_n_ctx_train(model);if(train<128)return false;
        cp.n_ctx=std::min(4096,train);cp.n_batch=512;cp.n_ubatch=256;
        cp.n_threads=cp.n_threads_batch=threads;
        ctx=llama_init_from_model(model,cp);
        return ctx!=nullptr;
    }
    int ask(const std::string&input){
        if(input.empty())return ST_BRAIN_UNSURE;
        const auto*vocab=llama_model_get_vocab(model);
        auto limit=llama_n_ctx(ctx);
        std::vector<llama_token> tokens(limit);
        int n=llama_tokenize(vocab,input.data(),(int)input.size(),tokens.data(),(int)tokens.size(),true,false);
        if(n<=0||uint64_t(n)+12>limit)return ST_BRAIN_UNSURE;
        llama_memory_clear(llama_get_memory(ctx),true);
        for(int i=0;i<n;i+=512)if(llama_decode(ctx,llama_batch_get_one(tokens.data()+i,std::min(512,n-i))))return ST_BRAIN_UNSURE;
        auto chain=std::unique_ptr<llama_sampler,decltype(&llama_sampler_free)>(llama_sampler_chain_init(llama_sampler_chain_default_params()),llama_sampler_free);
        auto*grammar=llama_sampler_init_grammar(vocab,brain::grammar,"root");if(!chain||!grammar){if(grammar)llama_sampler_free(grammar);return ST_BRAIN_UNSURE;}
        llama_sampler_chain_add(chain.get(),grammar);llama_sampler_chain_add(chain.get(),llama_sampler_init_greedy());
        std::string answer;
        for(int i=0;i<12;++i){
            llama_token token=llama_sampler_sample(chain.get(),ctx,-1);
            if(llama_vocab_is_eog(vocab,token))return brain::verdict(answer);
            char buf[64];int len=llama_token_to_piece(vocab,token,buf,sizeof(buf),0,false);
            if(len<=0||len>int(sizeof(buf))||answer.size()+len>9)return ST_BRAIN_UNSURE;
            answer.append(buf,len);
            if(llama_decode(ctx,llama_batch_get_one(&token,1)))return ST_BRAIN_UNSURE;
        }
        return ST_BRAIN_UNSURE;
    }
};
bool isolated(){
#ifdef _WIN32
    HANDLE token=nullptr;DWORD app=0,n=0;TOKEN_GROUPS caps{};
    bool ok=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenIsAppContainer,&app,sizeof(app),&n)&&app&&
        GetTokenInformation(token,TokenCapabilities,&caps,sizeof(caps),&n)&&!caps.GroupCount;
    if(token)CloseHandle(token);return ok;
#else
    return true; // Native developer evaluation only; shipped Windows worker checks token.
#endif
}
bool read(const std::string&path,std::string&body){
    std::ifstream f(path,std::ios::binary|std::ios::ate);auto n=f.tellg();if(n<0||n>brain::max_passage+2048)return false;
    body.resize(size_t(n));f.seekg(0);return body.empty()||bool(f.read(body.data(),n));
}
bool result(unsigned i,int v){
    auto path="verdict"+std::to_string(i)+".txt",tmp=path+".tmp";
    {std::ofstream f(tmp,std::ios::binary);f<<brain::name(v);f.close();if(!f)return false;}
    return !std::rename(tmp.c_str(),path.c_str());
}
}
int main(int argc,char**argv){
    // Windows always requires the verified zero-capability token, including eval.
    if(!isolated()||argc!=4)return 5;
    char*end=nullptr;long threads=strtol(argv[2],&end,10);if(*end||threads<1||threads>128)return 5;
    long count=strtol(argv[3],&end,10);if(*end||count<0||count>36000)return 5;
    try{
        Model model;if(!model.open("brain.gguf",(int)threads))return 2;
        if(!strcmp(argv[1],"scan")){
            for(unsigned i=0;i<(unsigned)count;++i){
                std::string question;
                if(!read("question"+std::to_string(i)+".txt",question)||!result(i,model.ask(question)))return 5;
            }
            return 0;
        }
        // The parent stages a labelled synthetic fixture only; no passage is printed.
        if(!strcmp(argv[1],"--eval")){
            std::ifstream in("brain_cases.txt");std::vector<brain::Case> cases;if(!brain::cases(in,cases))return 5;
            auto begin=std::chrono::steady_clock::now();unsigned correct=0;
            for(auto&c:cases)correct+=model.ask(brain::prompt(c.place,90000,c.text))==c.expected;
            double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
            std::ofstream out("eval.txt");out<<correct<<"/"<<cases.size()<<" correct; "<<seconds/cases.size()<<" seconds/question\n";return out?0:5;
        }
    }catch(...){}
    return 5;
}
