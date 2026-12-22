/****************************************************************************

    dogface.h
    the dog's portrait


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/* The original shows the dogs with the wolf's portrait. This one is not from
   the game: made with PixelLab from a description. Each letter is a colour
   of dog_colours. Used by fightui.c only. */

#define DOG_W 70
#define DOG_H 52

static const Uint32 dog_colours[] = {
    0xff000002, 0xff000106, 0xff00030d, 0xff010209, 0xff01050e,
    0xff05060b, 0xff080102, 0xff111220, 0xff1c202f, 0xff1f1f2a,
    0xff232637, 0xff244976, 0xff264972, 0xff2b2d3d, 0xff363a48,
    0xff3d4352, 0xff454a5a, 0xff4a5060, 0xff525765, 0xff563f44,
    0xff606572, 0xff614137, 0xff686d7a, 0xff727983, 0xff7a808a,
    0xff808790, 0xff989ea7, 0xffa7aeb8, 0xffadb5be, 0xffc2c7cb,
    0xffe9eeea, 0xfff6f8f9
};

static const char *const dog_face[DOG_H] = {
    "llllllllllllllllllllllllllllllllllllllllllllllllllllllllllllllllllllll",
    "llllllllllllllllllllllllllllllllllllllllllllllmmmmmmllllllllllllllllll",
    "llllllllllllllllllllllllllllllllllllllllllllmmmmmmmmmlllllllllllllllll",
    "llllllllllllllllllllllllllllllllllllllllllllcmbdbbbemmmmlmllllllllllll",
    "lllllllllllllllllllllmemllllllllllllllllllmcbbjxyyyyeccmmmllllllllllll",
    "llllllllllllllllllmbbbyemllmmmmmmmmmmmmmmlcufuxxyyyzzzybbbmmllllllllll",
    "lllllllllllllllllbbbsbfyemlmbbbddeeeeedddbpruwrsssnopzyxxxbemmllllllll",
    "lllllllllllllllbddyxxrnyyfecyxyyyzCCCBzyrrpuunnnddhhhjqxyxyyeemlllllll",
    "lllllllllllllbbpyyyyxxuppyzyyyyyyyECEEzzyyyppnndnknfaaapyyyyyybmllllll",
    "llllllllllllcwyyyyysnnpppyzzyyyyDEEEEEEyyyypqkdkkkddaaadoyyyyxamllllll",
    "lllllllllmceyyyyyxooookppyqzyyyyEEEEEEEDyyzzqqkjaaajjjjdjsyyyxabllllll",
    "lllllllmbbyzzzyyypaaaaffpqyzyzzEEEEEEEEEEyzzzqqijjjjjkkkddyyxyxbllllll",
    "lllllmcbxxyrryyyxhfkkakrpqyyyyDEEEEEEEEEEAzyyysskhjtttkkkaaqxyybmlllll",
    "lllllboyxxqrryyxijnbakkuyyyyyyyDEEEEEEEEEEyyyyxsrfdgtttkkjaboyybllllll",
    "lllllbrzuqrrryypddddkkrryyyyyyzDEEEEEEEEEEyyyyxqqqnnntttkbmmbbccmlllll",
    "llllmcrrrrrruyoddkkkkkrrqyyyyyyDEEEEEEEEEyyyzzyyrqnnnttkkbmmmmllllllll",
    "llllmcrrrrrryskaikkkrrrrqqyyyyyyDEEEEEEEEyyyyyyprrxooottnbmlllllllllll",
    "lllmmcsrrrrrykajiiksskrrrqpyyyyyxEEEEEEEzyqqyzzzqpxwooonnbllllllllllll",
    "lllmmdssrrrryfajiirsirrrrqyyppnuwEEEEEEEzrnnsyzzqpwwurnncmllllllllllll",
    "llllmcisrrszfajiiirkiqrrrzyoohkkwuEEEEEBuinnnnqzypdsuhncmlllllllllllll",
    "lllmlmbrssuAajiiipodiqqrzqnnnnkkswEEEEEBwknnnnnpypdrrppcmlllllllllllll",
    "lllllmbrrrwfdjjpppodiqqyppffaakkpuEEEEEBpknddaappqeryuwuemllllllllllll",
    "llllllbrrrwfgdirkrdkkiupoafgFgdnppEEEEEBokddEggdrqiiyzfdcmllllllllllll",
    "llllllboooeedfsskkdkkkppdgvggvgfppEEEEECoibggvvfhqiisywemlllllllllllll",
    "llllllmbbammdksnkakkkkpppgvvvvgfqwEEEEEEppdvvvgsrpiiewwcmlllllllllllll",
    "lllllllmmllmdonnnbkkkkksxzggggdrrDEEEEEEEosfggszxpinhhuqcmllllllllllll",
    "llllllllllmcnnnndkkkkqkrrzzzyyxxxCEEEEEEEByzzzzzpyqqejfubmllllllllllll",
    "llllllllllecndnndkkkrqrkrszyyyxxCCEEEEEEEExwzyxpoyqqkcqemmllllllllllll",
    "llllllllllllcdddkkkirrrrkssrryxxCEEEEEEEEEEwzyqqyyqqkcpcmlllllllllllll",
    "lllllllllllllddkkkkirrrrrkkrrzxCCEEEEEEEEEEEyyqyyyqrrnbmllllllllllllll",
    "llllllllllllmdkkkkkkrrrrrrrqzzxCCEEEEEEEEEEEyxyyyyrrwobmllllllllllllll",
    "lllllllllllleokkkkkkkrrrrrrzzzwCCEEEEEEEEEEEEqyyzrrzrzwcmlllllllllllll",
    "lllllllllllbookkkkkkkrrrrrrzzzCCCEEEEDCCBCEEEqyspkryzuyimmllllllllllll",
    "llllllllllldiyisskkkkkkkrrrrzzCCCEEEAfaaaayEEEqsskrrrzzwcmllllllllllll",
    "lllllllllllduuukkkkkkkkkrrrrrCCCCEEAfpoopjhCEEpsnrsszroAzcllllllllllll",
    "llllllllllewuuprkkkkkkkkkkrrrCCCCCCfprywEFqfEEEnnrwzzrrddcllllllllllll",
    "lllllllllbsoisArkkkkkkkkkkrrrCCCCCCfokkkkkkfEEEdprwzzFBemlllllllllllll",
    "lllllllllcddhBArqqkkkkkkkkrrrCCCCCCfdabkkddfEEEdpqqzyFDemlllllllllllll",
    "llllllllllmbyCssookkkkkkkkrrrCCCCCCfaakfkdfdEEEfqwwyywEAcmllllllllllll",
    "llllllllllldBBrssosskkkkkkrrrCCCCCCBekkdkndAEEEfspwCEwEEbmllllllllllll",
    "lllllllllleCBBBCCusikkkkkdorqCCCCCCBxddabdAEEEEdusuuEEEEbmllllllllllll",
    "llllllllllfCCCCCCCsACCCCssfrayCCCCCCBxsfiyAEEEzfEEEuEEECbmllllllllllll",
    "lllllllllmfCCoCCCCCCCCCCCxfsddzBCCBBBwsfwxADDDbEEEEEEAEEbmllllllllllll",
    "lllllllllbADjCCCCCCCCCCCBxxfuudozAyyondddwsyzdBEEEEEEBfFcmllllllllllll",
    "mllllllllbbdkCCuCCCCCCCBBBAwbuuuddbdddaaaaaadDEEEEEEEBhbmmllllllllllll",
    "mllllllllmmdjCCnCCCCCCCCxBBwwbbbzzzzzzzyxxzfBDEEEEEEECfbcmllllllllllll",
    "mlllllllllmdjCCsCCCBFBCBuuuuuuwwdduCCCCCCCfBBEEEEEEEEzfmmlllllllllllll",
    "mlllllllllmerkBkBCCCFBBBBuuuuwwwwwdddddffdBBBEEEEEEyEozcmlllllllllllll",
    "mllllllllmerriBnnCCyFBBBBuwBwwwwwwwwwwwwwBBBBEEEEEEpoozdmlllllllllllll",
    "lllllllllbrrrrkknCCAzDBBBBuuCwBwwwwwwwwyCBBCEEEEEAEpozzzcmllllllllllll",
    "llllllllmbrrrrrrnkBAzDBBBBBuBBBBszzuwwuBBBBCEEEEEABozzzzemlllllllmmmmm",
    "mmlmlllmcqrqrrrrkkkBzzBBBBBBBBBBBBzzwwBBBBBEEEEEAAxxyzzzzemmmmllllllll"
};
