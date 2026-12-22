#pragma once

#include <memory>

namespace assets { class Json; }
class ccSRDataGrp;
struct StfRoll4Text;

struct PcCredits {
    void Load(const assets::Json& credits);
    ccSRDataGrp* Pages(int volume) const;
    const StfRoll4Text* Roll(bool ending) const;

private:
    struct Data;
    std::shared_ptr<Data> data;
};
