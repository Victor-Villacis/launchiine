#include "menu/MenuActions.h"
#include "game/Sounds.h"
#include <cassert>
#include <iostream>

void Sounds::play(Id) {}
struct GuiTrigger {
    enum { CHANNEL_1=1, BUTTON_A=1, BUTTON_B=2, BUTTON_LEFT=4, BUTTON_RIGHT=8,
           BUTTON_UP=16, BUTTON_DOWN=32, BUTTON_L=64, BUTTON_R=128,
           BUTTON_PLUS=256, BUTTON_MINUS=512, STICK_L_UP=1024, STICK_L_DOWN=2048,
           STICK_L_LEFT=4096, STICK_L_RIGHT=8192 };
};
struct GuiController {
    int chan = 1, chanIdx = 0;
    struct { int buttons_d=0,x=0,y=0; bool validPointer=false; int buttons_h=0; } data, lastData;
};
struct MainWindow {
    MenuActions menuActions;
    int listMenu=0, choice=-1;
    size_t next=0;
    void moveShelf(ShelfLayout::Move);
    void updateShelf(GuiController*,bool);
    void closeListMenu() { menuActions={}; }
    void OnListMenuChosen(int,int i) { choice=i; closeListMenu(); }
    void OnListMenuCancelled(int) { choice=-2; closeListMenu(); }
    void show(size_t i=0) {
        choice=-1;
        menuActions.shelf=std::make_shared<Shelf::Page>(10,i,[this](size_t n){next=n;});
        auto &p=*menuActions.shelf;
        for(size_t k=p.first(); k<p.end(); ++k) p.add(Shelf::Kind::Installed,"Title","USB","U",0,1+k);
        p.drawn=true;
    }
};
#define _MAIN_WINDOW_H_
#include "menu/ShelfInput.cpp"

int main() {
    using namespace ShelfTargets;
    using G=GuiTrigger;
    MainWindow w;
    GuiController pad,remote;
    remote.chan=2; remote.chanIdx=1;
    auto press=[&](int edge){pad.data.buttons_d=edge; w.updateShelf(&pad,false);};
    auto point=[&](int px,int py){
        remote.data={G::BUTTON_A,px,py,true,G::BUTTON_A};
        w.updateShelf(&remote,false);
    };
    auto tap=[&](int px,int py,int edge=0){
        pad.data={edge,px,py,true};
        w.updateShelf(&pad,true);
    };
    w.show();
    press(G::BUTTON_A | G::BUTTON_DOWN);
    tap(x(6),y(6),G::BUTTON_A);
    assert(w.choice==-1 && w.menuActions.shelf->focus==0);
    press(G::STICK_L_RIGHT);
    point(x(2),y(2));
    press(G::BUTTON_A);
    assert(w.choice==-1 && w.menuActions.shelf->focus==1);
    w.menuActions.shelf->drawn=true;
    press(G::BUTTON_A);
    assert(w.choice==1);
    w.show();
    point(0,0);
    assert(w.choice==-1);
    point(x(7),y(7));
    assert(w.choice==-1 && w.menuActions.shelf->focus==7);
    w.menuActions.shelf->drawn=true;
    remote.lastData=remote.data;
    remote.data.buttons_h=remote.data.buttons_d=0;
    w.updateShelf(&remote,false);
    point(x(7),y(7));
    assert(w.choice==7);
    w.show();
    tap(next,footer);
    assert(w.next==8 && !w.menuActions.shelf);
    w.show(9);
    tap(x(3),y(3));
    assert(w.choice==-1);
    tap(x(0),y(0));
    assert(w.choice==-1 && w.menuActions.shelf->focus==8);
    w.menuActions.shelf->drawn=true;
    tap(x(0),y(0));
    assert(w.choice==0);
    w.show(8);
    press(G::BUTTON_MINUS);
    assert(w.next==0);
    w.show();
    remote.data={G::BUTTON_A,0,0,false};
    remote.lastData.validPointer=true;
    w.updateShelf(&remote,false);
    assert(w.choice==-1);
    point(back,footer);
    assert(w.choice==-2);
    w.show(9);
    tap(action,footer);
    assert(w.choice==1);
    std::cout<<"PASS shelf inputs, two controllers, mixed edges, stale pointer and partial pages\n";
}
