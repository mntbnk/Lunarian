#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <stdexcept>
namespace ff4 {
// Read-only, single-extent ISO9660 subset. No host paths or guest IO HLE.
struct IsoVolume {
    struct Node { std::uint32_t sector,size; bool directory; };
    std::uint64_t size;
    std::function<std::vector<std::uint8_t>(std::uint64_t,std::size_t)> reader;
    Node root{};
    static void require(bool b) { if (!b) throw std::runtime_error("Unsupported/invalid bounded ISO9660 directory"); }
    static std::uint32_t dual(const std::vector<std::uint8_t> &b,std::size_t p) {
        require(p+8<=b.size()); std::uint32_t le=0,be=0;
        for (unsigned i=0;i<4;++i) { le|=std::uint32_t(b[p+i])<<(8*i); be=(be<<8)|b[p+4+i]; }
        require(le==be); return le;
    }
    std::vector<std::uint8_t> bytes(std::uint64_t offset,std::size_t count) const {
        require(count<=1024*1024 && offset<=size && count<=size-offset);
        auto result=reader(offset,count); require(result.size()==count); return result;
    }
    Node record(const std::vector<std::uint8_t> &b,std::size_t p) const {
        require(p+34<=b.size()); const auto length=b[p];
        require(length>=34 && p+length<=b.size() && b[p+32]>0 && 33u+b[p+32]<=length &&
                b[p+1]==0 && (b[p+25]&~3u)==0 && b[p+26]==0 && b[p+27]==0 &&
                b[p+28]==1 && b[p+29]==0 && b[p+30]==0 && b[p+31]==1);
        Node n{dual(b,p+2),dual(b,p+10),(b[p+25]&2)!=0};
        require(std::uint64_t(n.sector)*2048<=size && n.size<=size-std::uint64_t(n.sector)*2048);
        return n;
    }
    IsoVolume(std::uint64_t length,decltype(reader) read):size(length),reader(std::move(read)) {
        auto pvd=bytes(16*2048,2048);
        require(pvd[0]==1 && std::string(pvd.begin()+1,pvd.begin()+6)=="CD001" && pvd[6]==1 &&
                std::uint64_t(dual(pvd,80))*2048==size && pvd[128]==0 && pvd[129]==8 && pvd[130]==8 && pvd[131]==0);
        require(pvd[156]==34 && pvd[188]==1 && pvd[189]==0);
        root=record(pvd,156); require(root.directory && root.size>0);
    }
    Node find(const std::string &path) const {
        require(!path.empty() && path.size()<=255 && path.front()!='/' && path.back()!='/');
        Node node=root; std::size_t begin=0;
        while (begin<path.size()) {
            const auto end=path.find('/',begin); const auto component=path.substr(begin,end==std::string::npos?end:end-begin);
            require(!component.empty() && component!="." && component!="..");
            for (char c:component) require((c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='.' || c=='-');
            require(node.directory && node.size>0 && node.size<=1024*1024);
            const auto directory=bytes(std::uint64_t(node.sector)*2048,node.size);
            bool found=false; Node child{};
            for (std::size_t p=0;p<directory.size();) {
                if (!directory[p]) { p=((p/2048)+1)*2048; continue; }
                require(directory[p]<=2048-p%2048);
                const auto candidate=record(directory,p); const auto n=directory[p+32];
                if (!(n==1 && directory[p+33]<=1)) {
                    std::string name(directory.begin()+p+33,directory.begin()+p+33+n);
                    if (name.ends_with(";1")) name.resize(name.size()-2);
                    if (name==component) { require(!found); found=true; child=candidate; }
                }
                p+=directory[p];
            }
            require(found); node=child;
            if (end==std::string::npos) break;
            begin=end+1;
        }
        return node;
    }
    std::vector<std::uint8_t> read_file(Node node,std::uint64_t offset,std::size_t count) const {
        require(!node.directory && offset<=node.size && count<=node.size-offset);
        return bytes(std::uint64_t(node.sector)*2048+offset,count);
    }
};
}
