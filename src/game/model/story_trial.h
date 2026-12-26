#pragma once
#include "fourth_beat.h"
#include <cmath>

// Only the chapter is saved. Leaving a machine resets its controls, never
// a collected fragment or a completed encounter.
struct StoryTrial {
    using T=FourthBeat;
    enum Task { Film, Choice, Knock, Brake, Wire, Tape };
    Task task=Film;
    float age=0, started=0, error=0, success=0;
    int cursor=0, answered=0;
    bool holding=false;
    std::array<int,6> turns{};
    int columns=0;
    static constexpr std::array notes{0,3,1,2};
    static constexpr float playback=3.6f;

    void begin(const T& tale,bool importing) {
        *this={};
        if (importing) task=Choice;
        else if (tale.step==T::Wake || tale.step==T::Order || tale.step==T::Echo ||
                 tale.step==T::Stomp || tale.step==T::Rattle) task=Knock;
        else if (tale.step==T::Latch || (tale.exploring() && (tale.station==0 || tale.station==2))) {
            task=Wire;
            if (tale.step==T::Latch) { columns=3; turns={1,3,0,3,1,2}; }
            else if (!tale.station) { columns=2; turns={1,0,3,2}; }
            else { columns=3; turns={1,3,1,2,2,0}; }
        } else if (tale.exploring() && tale.station==1) task=Brake;
        else if (tale.exploring() && tale.station==3) task=Tape;
        else if (tale.line().second) task=Choice;
    }

    // Work out where power really flows from the west socket. Each elbow
    // has two ports, numbered clockwise starting at north.
    unsigned powered() const {
        unsigned lit=0;
        int cell=0, entry=3;
        while (!(lit & (1u<<cell))) {
            const int a=turns[cell], b=(a+1)%4;
            if (entry!=a && entry!=b) break;
            lit|=1u<<cell;
            const int exit=entry==a?b:a;
            const int x=cell%columns+(exit==1)-(exit==3);
            const int y=cell/columns+(exit==2)-(exit==0);
            if (x<0 || x>=columns || y<0 || y>=2) break;
            entry=(exit+2)%4;
            cell=x+y*columns;
        }
        return lit;
    }
    bool connected() const {
        const int end=columns==2?1:5;
        return powered()==(1u<<(2*columns))-1 && (turns[end]==0 || turns[end]==1);
    }
    float beatTime() const { return std::fmod(age-started,3.8f); }
    int light() const {
        const float t=age-started;
        if (success>0) return 3;
        if (task==Tape) return t<playback && std::fmod(t,.9f)<.68f ? notes[std::min(3,int(t/.9f))] : -1;
        if (task==Brake) return holding ? std::min(int(t/.55f),3) : -1;
        const float beat=beatTime();
        if (beat<.32f) return 0;
        if (beat>=.6f && beat<.92f) return 1;
        if (beat>=1.2f && beat<2.f) return 2;
        return beat>=2.4f && beat<3.25f ? 3 : -1;
    }
    void miss() {
        started=age;
        error=.85f;
        answered=0;
        holding=false;
    }
    void tick(float elapsed) {
        age+=elapsed;
        error=std::max(0.f,error-elapsed);
        if (holding && age-started>=2.65f) miss();
        if (success>0) success+=elapsed;
    }

    void press() {
        if (task!=Brake || holding || success>0) return;
        error=0;
        started=age;
        holding=true;
    }
    void act(int index) {
        if (success>0) return;
        if (task==Wire) {
            turns[index]=(turns[index]+1)%4;
            if (!connected()) return;
        } else if (task==Tape) {
            if (age-started<playback) return;
            if (index!=notes[3-answered]) return miss();
            if (++answered<4) return;
        } else if (task==Brake) {
            if (!holding) return;
            if (light()!=3) return miss();
            holding=false;
        } else if (task==Knock && light()!=3) return miss();
        success=.001f;
        error=0;
    }
};
