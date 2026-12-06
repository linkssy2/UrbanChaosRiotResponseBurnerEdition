"""Supply the selected console identity to kernel exports and the Guide."""
from pathlib import Path


HELPERS = r'''
static bool ConsoleRange(uint32_t address,uint32_t length) {
    if(!address||uint64_t(address)+length>0x100000000ull)return false;
    for(uint64_t page=address&~uint64_t(4095);page<uint64_t(address)+length;page+=4096)
        if(!mem::IsCommitted(uint32_t(page)))return false;
    return true;
}
static void InitOnlineConsole() {
    if(const auto& identity=trial_online::RuntimeConsole())
        std::memcpy(HostPtr(DataAddress(323)),identity->hdd_key.data(),16);
}
static void FillOnlineFactory(uint32_t value,const trial_online::ConsoleIdentity& identity) {
    std::memcpy(HostPtr(value+0x34),identity.serial.data(),12);
    std::memcpy(HostPtr(value+0x40),identity.mac.data(),6);
    std::memcpy(HostPtr(value+0x48),identity.online_key.data(),16);
    W32(value+0x30,0);
    uint64_t sum=0;
    for(uint32_t offset=0x30;offset<0x60;offset+=4){
        sum+=R32(value+offset);sum=(sum&0xffffffff)+(sum>>32);
    }
    sum=(sum&0xffffffff)+(sum>>32);
    W32(value+0x30,~uint32_t(sum));
}
'''

QUERY = r'''
    const auto& identity=trial_online::RuntimeConsole();
    if(identity&&(index==0x100||index==0x101||index==0x102||index==0xffff)) {
        const uint32_t size=index==0x100?12:index==0x101?6:index==0x102?16:256;
        if((type_out&&!ConsoleRange(type_out,4))||(result_len&&!ConsoleRange(result_len,4)))return kInvalidParameter;
        if(result_len)W32(result_len,size);
        if(type_out)W32(type_out,3);
        if(len<size)return kBufferTooSmall;
        if(!ConsoleRange(value,size))return kInvalidParameter;
        if(index!=0xffff){
            const auto* data=index==0x100?identity->serial.data():index==0x101?identity->mac.data():identity->online_key.data();
            std::memcpy(HostPtr(value),data,size);return kSuccess;
        }
        // Bound the existing full-image writer to the EEPROM, not caller capacity.
        len=size;
    }
'''


def patch(source):
    def once(old,new):
        nonlocal source
        if source.count(old)!=1:raise ValueError('Console source contract changed: '+old[:70])
        source=source.replace(old,new,1)
    once('void InitKernelData() {', HELPERS+'\nvoid InitKernelData() {\n    InitOnlineConsole();')
    once('    uint32_t index = a[0], type_out = a[1], value = a[2], len = a[3], result_len = a[4];',
         '    uint32_t index = a[0], type_out = a[1], value = a[2], len = a[3], result_len = a[4];'+QUERY)
    once('        if (result_len) W32(result_len, 0x100);',
         '        if(identity)FillOnlineFactory(value,*identity);\n        if (result_len) W32(result_len, 0x100);')
    return '#include "xbe_online_console.h"\n'+source


def prepare(area):
    area=Path(area);path=area/'src/compat/xboxkrnl.cpp'
    source=patch(path.read_text())
    path.write_text(source)
    for name in ('xbe_online_console.h','xbe_online_account.h','xbe_online_json.h'):
        (area/'src/common'/name).write_bytes(Path(__file__).with_name(name).read_bytes())
    start=source.index('KERNEL_EXPORT(24, ExQueryNonVolatileSetting, 5)')
    query=source[start:source.index('KERNEL_EXPORT(1, AvGetSavedDataAddress',start)]
    fixture=Path(__file__).with_name('test_xbe_online_console.cpp').read_text()
    fixture=fixture.replace('// EMITTED_CONSOLE_HELPERS',HELPERS).replace('// EMITTED_CONSOLE_QUERY',query)
    (area/'src/compat/test_online_console.cpp').write_text(fixture)
