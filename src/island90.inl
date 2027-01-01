// Keep the opt-in key from v9.0. The music surface owns its entire lifetime.
bool islandOn90 = false;
double timer90 = 0;
shared_ptr<notch::Island> island;
void syncIsland90() {
    if (test) return;
    if (!islandOn90) {
        island.reset();
        return;
    }
    if (!island) {
        island = make_shared<notch::Island>();
        if (!island->create()) {
            island.reset();
            islandOn90=false;
            notice(L"无法创建灵动岛");
        }
    }
}
