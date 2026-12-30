#include "gui/InputFrame.h"
#include "gui/GridViewport.h"
#include "menu/SplashTransition.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
    struct Keys {
        static constexpr uint32_t BUTTON_HOME=2, BUTTON_SYNC=1, A=32768, X=8192;
    };
    struct Report {
        uint32_t buttons_h=0,buttons_d=0,buttons_r=0;
        bool touched=false;
    };

    void controllerFrames() {
        InputFrame f;
        for (size_t system=0;system<5;++system) {
            for (size_t action=0;action<5;++action) {
                for (const auto key : {Keys::BUTTON_HOME, Keys::BUTTON_SYNC}) {
                    f.begin();
                    for(size_t i=0;i<5;++i) {
                        const auto combined=(i==system ? key : 0u) | (i==action ? Keys::X : 0u);
                        f.sample<Keys>(i,Report{combined,combined},false);
                    }
                    assert(f.systemInput());
                    for(size_t i=0;i<5;++i) assert(!f.take(i));
                    f.begin();
                    f.sample<Keys>(system,Report{0,0,key},false);
                    assert(f.systemInput() && !f.take(system));
                }
            }
        }
        // Multiple channels are read, but only one edge reaches a widget.
        for (size_t first=0;first<5;++first) {
            f.begin();
            for (size_t i=first;i<5;++i) f.sample<Keys>(i,Report{Keys::A,Keys::A},false);
            for (size_t i=0;i<5;++i) assert(f.take(i)==(i==first));
        }
        f.begin();
        f.sample<Keys>(0,Report{0,0,0,true},false);
        f.sample<Keys>(3,Report{Keys::A,Keys::A},false);
        assert(f.take(0) && !f.take(3));
        f.reset();
        for (int frame=0;frame<180;++frame) {
            f.begin();
            f.sample<Keys>(0,Report{0,0,0,true},false);
            f.sample<Keys>(1,Report{Keys::A,Keys::A},false);
            f.sample<Keys>(2,Report{},false);
            assert(!f.take(0) && !f.take(1) && f.take(2)==(frame!=0));
        }
        f.begin();
        f.sample<Keys>(0,Report{},true);
        f.sample<Keys>(1,Report{0,0,Keys::A},false);
        assert(!f.take(0) && !f.take(1));
        f.begin();
        f.sample<Keys>(1,Report{Keys::A, Keys::A},false);
        assert(f.take(1));
        for (int dropout=0;dropout<2;++dropout) {
            for(int i=0;i<10;++i) {
                f.begin();
                assert(f.missingGamePad()==(i==2));
                assert(!f.take(0));
            }
            f.begin();
            f.sample<Keys>(0,Report{Keys::A,Keys::A,0,true},false);
            f.sample<Keys>(1,Report{Keys::A,Keys::A},false);
            assert(!f.take(0) && f.take(1));
            f.begin();
            f.sample<Keys>(0,Report{},true);
            assert(!f.take(0));
            f.begin();
            f.sample<Keys>(0,Report{Keys::A,Keys::A},false);
            assert(f.take(0));
        }
        // A confirmed disconnect differs from a dropped sample. Even
        // one frame must rearm touch and A before accepting the next edge.
        f.begin();
        assert(f.missingGamePad(true) && !f.missingGamePad(true));
        for (const auto contact : {Report{Keys::A, Keys::A}, Report{0, 0, 0, true}, Report{}}) {
            f.begin();
            f.sample<Keys>(0, contact, false);
            assert(!f.take(0));
        }
        f.begin();
        f.sample<Keys>(0,Report{Keys::A, Keys::A},false);
        assert(f.take(0));
        assert(InputFrame::ambiguous(Report{0,Keys::A|Keys::X}));
        assert(InputFrame::ambiguous(Report{0,Keys::A,0,true}));
        assert(!InputFrame::ambiguous(Report{Keys::A,Keys::A}));
    }

    void pointerOwnership() {
        GamePicker::GridPointer p;
        for(int owner=1;owner<=4;++owner) {
            for(int lost=0;lost<=4;++lost) {
                p.clear();
                assert(!p.confirm(owner,7,6));
                p.observe(owner,true,false);
                p.clear(lost);
                assert(p.confirm(owner,7,6)==(lost!=0 && lost!=owner));
            }
        }
    }

    void splashLifetime() {
        struct View {
            bool drawn=false;
            bool complete() const { return drawn; }
        };
        for (size_t i=1;i<=10000;++i) {
            View pad,tv;
            std::vector<View*> detached;
            SplashTransition<View> splash{i,&pad,&tv};
            auto release=[&](View *v){
                assert(!splash.id);
                detached.push_back(v);
            };
            assert(!splash.finish(false,release));
            (i%2 ? pad : tv).drawn=true;
            assert(!splash.finish(false,release));
            assert(detached.empty());
            const bool cancelled=i%3==0;
            if(!cancelled) tv.drawn=pad.drawn=true;
            assert(splash.finish(cancelled,release)==i);
            assert(!splash.finish(false,release) && !splash.finish(true,release));
            assert(detached.size()==2 && detached[0]==&pad && detached[1]==&tv);
        }
    }
}

int main() {
    controllerFrames();
    pointerOwnership();
    splashLifetime();
    std::cout<<"PASS HOME and SYNC priority, fresh input after suspension, pointer ownership and 10000 splash transitions\n";
}
