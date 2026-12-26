// EVP equivalents of the title's BCrypt guest exports. Preserve the same
// table, block alignment and feedback semantics, including in-place calls.
inline void Crypt(unsigned cipher,size_t size,void* output,const void* input,const void* table,unsigned encrypt,uint8_t* feedback) {
    if (size%8 || size>INT_MAX) throw std::invalid_argument("Invalid Xbox DES block length");
    if (!size) return;
    const auto* p=static_cast<const uint8_t*>(table);
    if (std::memcmp(p,"UCD1",4) || p[4]!=(cipher?24:8))
        throw std::invalid_argument("Uninitialized Xbox DES table");
    std::array<uint8_t,24> key{};
    // The same three keys implement the guest's single-key mode without
    // activating legacy providers for other OpenSSL clients.
    for (size_t i=0; i<3; ++i) std::memcpy(key.data()+8*i,p+8+(cipher?8*i:0),8);
    std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
    const auto* mode=feedback ? EVP_des_ede3_cbc() : EVP_des_ede3_ecb();
    const bool ready=ctx && EVP_CipherInit_ex(ctx.get(),mode,nullptr,key.data(),feedback,encrypt!=0)==1;
    OPENSSL_cleanse(key.data(),key.size());
    if (!ready || EVP_CIPHER_CTX_set_padding(ctx.get(),0)!=1)
        throw std::runtime_error("Xbox DES provider failed");
    std::vector<uint8_t> result(size+EVP_MAX_BLOCK_LENGTH);
    int written=0, tail=0;
    if (EVP_CipherUpdate(ctx.get(),result.data(),&written,static_cast<const uint8_t*>(input),int(size))!=1 ||
        EVP_CipherFinal_ex(ctx.get(),result.data()+written,&tail)!=1 || size_t(written)+tail!=size) {
        OPENSSL_cleanse(result.data(),result.size());
        throw std::runtime_error("Incomplete Xbox DES output");
    }
    if (feedback) {
        const uint8_t* last=encrypt ? result.data() : static_cast<const uint8_t*>(input);
        std::memmove(feedback,last+size-8,8);
    }
    std::memmove(output,result.data(),size);
    OPENSSL_cleanse(result.data(),result.size());
}
