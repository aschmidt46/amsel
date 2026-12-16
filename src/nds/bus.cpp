#include "bus.h"
#include <iostream>
#include "framework/stringlib.h"
#include <assert.h>

using namespace nds;

void nds::SharedBus::loadCartHLE(const std::vector<uint8_t> &bytes)
{
    if(bytes.size() == 0) return;
    gameCart = Cartridge(this, bytes);
    gameCart.romControl = {.state = {.key1Gap1Length = 0x08F8, .key1Gap2Length = 0x18}};
    nds9romRomStart = *(Word*)(bytes.data() + 0x20);
    if(nds9romRomStart < 0x8000){
        std::cout << "WARNING: SECURE AREA PRESENT, ROM OFFSET: " << getHex0x(nds9romRomStart, 8) << "\n";
        // throw;
    }

    bus9->cpu.initHLEBoot();
    bus7->cpu.initialNDS();

    bus7->POSTFLG = 1;
    bus9->POSTFLG = 1;

    // nds9romRomStart &= ~0xFFF; // align 0x1000
    nds9romRamStart = *(Word*)(bytes.data() + 0x28);
    nds9romSize = *(Word*)(bytes.data() + 0x2C);

    nds7romRomStart = *(Word*)(bytes.data() + 0x30);
    nds7romRamStart = *(Word*)(bytes.data() + 0x38);
    nds7romSize = *(Word*)(bytes.data() + 0x3C);

    // std::cout << "nds9rom off: " << getHex0x(nds9romRomStart, 8) << "\n";
    
    Word entrynds9 = *(Word*)(bytes.data() + 0x24);
    Word entrynds7 = *(Word*)(bytes.data() + 0x34);
    // std::cout << "nds9entry: " << getHex0x(entrynds9 - nds9romRamStart, 8) << "\n";

    // std::cout << "Start in " << getHex0x(nds9romRomStart + (entrynds9 - nds9romRamStart), 8) << "\n";
    
    bus7->cpu.setPC(entrynds7);
    bus7->cpu.setLR(entrynds7);
    bus7->cpu.setIP(entrynds7);
    bus9->cpu.setPC(entrynds9);
    bus9->cpu.setLR(entrynds9);
    bus9->cpu.setIP(entrynds9);

    // Werte von gbatek
    // bus7->writeByte(0x04000300, 1);
    // bus9->writeByte(0x04000300, 1);
    bus9->writeByte(0x04000247, 0x03);
    bus9->writeHalfWord(0x027FF850, 0x5835);
    bus9->writeHalfWord(0x027FF880, 0x0007);
    bus9->writeHalfWord(0x027FF884, 0x0006);
    bus9->writeHalfWord(0x027FFC10, 0x5835);
    bus9->writeHalfWord(0x027FFC30, 0xFFFF);
    bus9->writeHalfWord(0x027FFC40, 0x0001);

    bus7->BIOSPROT.raw = 0x1204;

    // Generate cart ID
// 1st byte - Manufacturer (eg. C2h=Macronix) (roughly based on JEDEC IDs)
// 2nd byte - Chip size (00h..7Fh: (N+1)Mbytes, F0h..FFh: (100h-N)*256Mbytes?)
// 3rd byte - Flags
//   0   Maybe Infrared flag? (in case ROM does contain on-chip infrared stuff)
//   1   Unknown (set in some 3DS carts)
//   2-7 Zero
// 4th byte - Flags
//   0-2 Zero
//   3   Seems to be NAND flag (0=ROM, 1=NAND) (observed in only ONE cartridge)
//   4   3DS Flag (0=NDS/DSi, 1=3DS)
//   5   Zero   ... set in ... DSi-exclusive games? (support cmd B5h/D6h ?)
//   6   DSi flag (0=NDS/3DS, 1=DSi)
//   7   Cart Protocol Variant (0=older/smaller carts, 1=newer/bigger carts)
    chipID = 0xC2; // Manufacturer = Macronix
    if (bytes.size() >= 1024 * 1024 && bytes.size() <= 128 * 1024 * 1024) {
        chipID |= ((bytes.size() >> 20) - 1) << 8;
    } else {
        chipID |= (0x100 - (bytes.size() >> 28)) << 8;
    }

    HalfWord secureCRC16 = *(HalfWord*)(bytes.data() + 0x6C);

    HalfWord headerCRC16 = *(HalfWord*)(bytes.data() + 0x15E);

    bus9->writeWord(0x027FF800, chipID);
    bus9->writeWord(0x027FF804, chipID);

    bus9->writeHalfWord(0x027FF808, headerCRC16);
    bus9->writeHalfWord(0x027FF80A, secureCRC16);

    bus9->writeWord(0x027FFC00, chipID);
    bus9->writeWord(0x027FFC04, chipID);

    // copy header
    for(size_t i = 0; i < 0x170; i+=4){
        // writeByte(0x027FFE00 + i, bytes[i]);
        bus9->writeWord(0x027FFE00 + i, *(Word*)&bytes[i]);
    }

    std::cout << "rom start: " << getHex0x(nds9romRomStart, 8) << "\n";
    std::cout << "load to: " << getHex0x(nds9romRamStart, 8) << "\n";
    std::cout << "entry: " << getHex0x(entrynds9, 8) << "\n";
    std::cout << "sz: " << getHex0x(nds9romSize, 8) << "\n";

    
    size_t j = nds9romRamStart;
    size_t rom9End = nds9romRomStart < 0x8000 ? (nds9romRomStart + nds9romSize > 0x8000 ? nds9romRomStart + nds9romSize : 0x8000) : nds9romRomStart + nds9romSize;
    for(size_t i = nds9romRomStart; i < rom9End; i++){
        bus9->writeByte(j, bytes[i]);
        j++;
    }

    j = nds7romRamStart;
    for(size_t i = nds7romRomStart; i < nds7romRomStart + nds7romSize; i++){
        bus7->writeByte(j, bytes[i]);
        j++;
    }

    Word firmwareBase = 0x027FFC80;
    for(Word i = 0x3FE00; i < 0x3FE6C; i++){
        writeByte(firmwareBase, bus7->spi.firmware.flashData[i]);
        firmwareBase++;
    }
}

void nds::SharedBus::loadCart(const std::vector<uint8_t> &bytes)
{
    if(bytes.size() == 0) return;
    gameCart = Cartridge(this, bytes, false);

    chipID = 0xC2; // Manufacturer = Macronix
    if (bytes.size() >= 1024 * 1024 && bytes.size() <= 128 * 1024 * 1024) {
        chipID |= ((bytes.size() >> 20) - 1) << 8;
    } else {
        chipID |= (0x100 - (bytes.size() >> 28)) << 8;
    }
}

Byte nds::SharedBus::readByte(Word addr)
{
    if(addr >= 0x02000000 && addr < 0x03000000){
        // main mem
        addr -= 0x02000000;
        return mainMemory[addr % 0x40'0000];
    }
    return 0;
}

void nds::SharedBus::writeByte(Word addr, Byte val)
{
    if(addr >= 0x02000000 && addr < 0x03000000){
        // main mem
        addr -= 0x02000000;
        mainMemory[addr % 0x40'0000] = val;
    }
}

bool nds::SharedBus::canAccessGameCart(const bool isNDS9) const
{
    const bool rightsArm7 = ((EXMEMCNT >> 11) & 1u) > 0;
    return rightsArm7 ^ isNDS9;
}

void nds::SharedBus::PPUEnteredHBlank()
{
    bus7->PPUEnteredHBlank();
    bus9->PPUEnteredHBlank();
}

void nds::SharedBus::PPUEnteredVBlank()
{
    bus7->PPUEnteredVBlank();
    bus9->PPUEnteredVBlank();
}

void nds::SharedBus::PPULeftHBlank()
{
    if(lcd->vCount >= 2 && lcd->vCount < 194){
        int block = 5;
        for(int i = 0; i < 4; i++){
            if(bus9->dma[i].getStartTiming() == DMA_SYNC_OR_WIRELESS_SPECIAL && bus9->dma[i].isEnabled()){ // Video Capture dma, siehe gbatek addendum melonds
                block = i;
                break;
            }
        }
        if(block < 5){
            bus9->dma[block].commenceTransfer();
        }
    }
    if(lcd->vCount == 194){
        for(int i = 0; i < 4; i++){
            if(bus9->dma[i].getStartTiming() == DMA_SYNC_OR_WIRELESS_SPECIAL && bus9->dma[i].isEnabled()){
                bus9->dma[i].Control.raw &= ~(1u << 15);
            }
        }
    }
}

void nds::SharedBus::PPULeftVBlank()
{
}

void nds::SharedBus::cmdFifoLessThanHalf()
{
    for(auto &d : bus9->dma){
        if(d.getStartTiming() == DMA_GEOMETRY_COMMAND_FIFO && d.isEnabled()){
            d.commenceTransfer();
            return;
        }
    }
}

void nds::SharedBus::onDataWordArrived()
{
    if(canAccessGameCart(false)){
        bus7->onDataWordArrived();
    }
    else{
        bus9->onDataWordArrived();
    }
}

void SharedBus::init()
{
    bus7 = std::make_shared<Bus7>(this);
    bus7->init();
    bus9 = std::make_shared<Bus9>(this);
    bus9->init();
    lcd = std::make_shared<LCD>(this);
    lcd->init();
    ipc = std::make_shared<IPC>(this);
    scheduler = std::make_shared<gba::Scheduler<EventType, SharedBus>>(this);
    scheduler->init();
}

void nds::SharedBus::setIF(int bit, bool val)
{
    bus7->setIF(bit, val);   
    bus9->setIF(bit, val);
}

void nds::SharedBus::setIFSingleBus(int bit, bool val, bool nds9)
{
    if(nds9){
        bus9->setIF(bit, val);
    }
    else{
        bus7->setIF(bit, val);
    }
}

void nds::SharedBus::setHalt()
{
    halted = true;
}

uint32_t *nds::SharedBus::accessFramebuffer()
{
    return lcd->accessFramebuffer();
}

std::pair<float, float> nds::SharedBus::getSample()
{
    return bus7->sound.getSample();
}

void nds::SharedBus::clock()
{

    [[unlikely]] if(stepBack && clocks == haltAt){
        stepBack = false;
        halted = true;
    }

    [[unlikely]] if(halted && steps <= 0) return;




    clocks++;

    lcd->engine3D.clockGeometry();

    bus7->clock();
    bus9->clock();
    scheduler->increaseTime();
    bus9->maths.clock();
    if(steps > 0)
        steps--;

}

uint64_t nds::SharedBus::tick()
{

    [[unlikely]] if(bus9->cpu.debug){
        clock();
        return 1;
    }

    scheduler->handleDueEvents();

    uint64_t maxCycles = std::min(maxConsecutiveCycles, std::max(scheduler->getNextEventAt() - clocks, uint64_t{1}));

    bus7->cpu.runFor(bus7->interruptPending, maxCycles);
    bus7->clocks += maxCycles;
    bus9->cpu.runFor(bus9->interruptPending, bus9->IME.raw & 1u, 2 * maxCycles);
    bus9->clocks += maxCycles;
    
    for(uint64_t i = 0; i < maxCycles; i++){
        // bus7->clock();
        bus9->maths.clock();
        lcd->engine3D.clockGeometry();
    }
    scheduler->increaseTimeBy(maxCycles);
    clocks += maxCycles;
    return maxCycles;
}

void nds::SharedBus::press(int i){
    if(i < 16){
        KEYINPUT.raw &= ~(1u << i);
        if(KEYCNT.raw & (1u << 14)){ // IRQ enable
            if(KEYCNT.raw & (1u << i)){
                if(KEYCNT.raw & (1u << 15)){ // AND
                    if((KEYINPUT.raw & 0b1111111111u) == 0){
                        setIF(12, true);
                    }
                }
                else{
                    setIF(12, true);
                }
            }
        }
    }
    else{
        i -= 16;
        EXKEYINPUT &= ~(1u << i);
    }
}

void nds::SharedBus::release(int i){
    if(i < 16){
        KEYINPUT.raw |= (1u << i);
    }
    else{
        i -= 16;
        EXKEYINPUT |= (1u << i);
    }
}
