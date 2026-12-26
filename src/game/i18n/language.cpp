#include "language.h"
#include <iterator>
#include <unordered_map>

namespace i18n {
namespace {
using Catalog=std::unordered_map<std::string_view,const char*>;
struct Language {
    std::string_view code;
    const char* name;
    Catalog catalog;
};
const Language languages[]{
    {"de","DEUTSCH",{}},
#include "en.inc"
};
const Catalog* active=nullptr;

size_t indexOf(std::string_view code) {
    for (size_t i=0;i<std::size(languages);++i)
        if (languages[i].code==code) return i;
    return 0;
}
}

std::string_view supported(std::string_view code) {
    return languages[indexOf(code)].code;
}

std::string_view cycle(std::string_view code,int direction) {
    constexpr auto count=std::size(languages);
    return languages[(indexOf(code)+(direction<0 ? count-1 : 1))%count].code;
}

const char* nativeName(std::string_view code) {
    return languages[indexOf(code)].name;
}

void select(std::string_view code) {
    const auto index=indexOf(code);
    active=index ? &languages[index].catalog : nullptr;
}

const char* tr(const char* message) {
    if (!active) return message;
    const auto it=active->find(message);
    return it==active->end() ? message : it->second;
}

std::string format(const char* message,std::initializer_list<std::string_view> values) {
    std::string_view text=tr(message);
    std::string result;
    result.reserve(text.size());
    for (size_t i=0;i<text.size();++i) {
        if (text[i]=='{' && i+2<text.size() && text[i+2]=='}' &&
            text[i+1]>='0' && text[i+1]<='9') {
            const size_t index=text[i+1]-'0';
            if (index<values.size()) {
                result+=values.begin()[index];
                i+=2;
                continue;
            }
        }
        result+=text[i];
    }
    return result;
}
}
