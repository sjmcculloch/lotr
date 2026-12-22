/****************************************************************************

    dogface.h
    the dog's portrait


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/* The original shows the dogs with the wolf's portrait. This one, of the
   same size, is our own (modelled and shaded by a small program); each
   letter is a colour of dog_colours. Used by fightui.c only. */

#define DOG_W 68
#define DOG_H 54

static const Uint32 dog_colours[] = {
    0xff143c1c, 0xff747074, 0xff9494a4, 0xffdcd0bc, 0xff4c2c20,
    0xff848494, 0xff143c1c, 0xffc8bcac, 0xff948c88, 0xff30303c,
    0xffa49898, 0xff143c1c, 0xffb0a8a4, 0xff74383c, 0xff403c44,
    0xff242024, 0xff484850, 0xff601010, 0xff545058, 0xff5c5460,
    0xff7c787c, 0xffc42018, 0xffa41c14, 0xff8c8080, 0xff080c0c,
    0xff989090, 0xfffffcec, 0xfff4e8d4, 0xffb45858, 0xff686468
};

static const char *const dog_face[DOG_H] = {
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaaaaaaaaaaaayyyyyyyyyyyyaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaaaaaaaaaayyiizzziiiixbuyyaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaaaaaaaayyzzkkkzzimBABdixbyyaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaaaaaaayzkkkkkmkkzzBAABdhxubyaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaaaaayyzkkkkkmkkzzimAABBBmubDyaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaayyyyDuxzkmkkmkkzziidABBBhxbbbyyyyyyaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaytssssqDxkkkkkmkzziimAABBdxubbDsttqoyaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaytDssssqoukkkkkkziiiiidABBBuubbbtqssqoyaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayttDtssqojuzkzkkkziiziiiBBBBkubbbDqqqqojyaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaystttssqjouzkzkkkziizixxBBBBhubbDtsoooojyaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayqtttsqojsxikzzzzkxizzixBBBBhuDDDtqjjoojyaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayssttsqjpDxiziizzziizzixdBABkubbDDqopjooyaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayssstsqpjDxziiizzzixiiiuhBBBhuubbDsopjoojyaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaystttsopqDxziizkkzzxixxumBBBduuuubDqjpoojyaaaaaaaaaaaaaaaa",
    "aaaaaaaaaytttttsopqDxziizkkiixxuuukdddBuuxuDDqjpjojyaaaaaaaaaaaaaaaa",
    "aaaaaaaaaysttttsojqDuzzxxzkxxuubDDiddhdbbbbttqjpjojpyaaaaaaaaaaaaaaa",
    "aaaaaaaaaystttsqjjqDuzzxuuxbDDDtttbmhmhDDttqoojpjoopyaaaaaaaaaaaaaaa",
    "aaaaaaaaytttstsqjjsbuizxbbDoeppposDcmcussjpppjjpjoojyaaaaaaaaaaaaaaa",
    "aaaaaaaayttssssopjsbxiixuboniByypqDccfoqjdjyejjppoojyaaaaaaaaaaaaaaa",
    "aaaaaaaayttsssqopotbiiixuuenosyypsfcffqjpxpyeooppjojyaaaaaaaaaaaaaaa",
    "aaaaaaaayttsssqjpoDuizziuuoneyypptimcctjeyyynqqjpjojyaaaaaaaaaaaaaaa",
    "aaaaaaaysttssqqjpoDxzkzixuteneeeoDidhmuoeeeeqtqjpjojpyaaaaaaaaaaaaaa",
    "aaaaaaaysttssqopjqbxzkkzxuboeeeobxmddddujpppqDsqppjjpyaaaaaaaaaaaaaa",
    "aaaaaaayqstsqqjpjsbxizzzxbbDDtDbudBAAABsboppyotsppjjpyaaaaaaaaaaaaaa",
    "aaaaaaayssssqoppotuxiizixbDDtDuxdAAAAAxttppyypsqppjjpyaaaaaaaaaaaaaa",
    "aaaaaaayqsssqopqoDuxixixubDttDukAAAAAAxpppyyypsoppjjpyaaaaaaaaaaaaaa",
    "aaaaaaaysssqqjyyoDbxxxxubDtssDbhAAAAAAhjyyyyysqjppjjpyaaaaaaaaaaaaaa",
    "aaaaaaayqqsoopyyqbbuxuubDtsqqtDBAAAAAABdusjqbfojpjjjyaaaaaaaaaaaaaaa",
    "aaaaaaayoqqojyaysmhhdhkhuDDoqsbAAAAAAABBBdhmffDojjjpyaaaaaaaaaaaaaaa",
    "aaaaaaaayoojyaaayxhhhhhhmfutstbBAAAAABBddhcffffyjjjpyaaaaaaaaaaaaaaa",
    "aaaaaaaaayyyaaaykifcmmcccfbsqqohBAAABddmcfuuffbyyppyaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaayikkxuffcuuubstDDbmddddmcuubufbbyaayyaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaaayzzzizmffbbbbufccbooDDuDtsqtttstyaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaayizzziuhmcfffccmmmhmDojpppeneppyyaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaaayizzzixkhhmmmmhhhhBBdmzuDsCCnnyaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaayizizzixxhhhhhhdhcccmhdddddhmCnyaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaaayizzzkizxhddddddmccccfffufxxDnnyaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaayxizzzzkmkdBBddBdhccccmmmcCCCnnnyaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaayziizzzkzdAABBBBddmcmmhmmhCCCnnyaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaayzziizkkkmAAABBBdddmmhhhmhkCCnnyaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaaayzkzizzkkmAAAABBdBdhhhddhhmbntyaaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayxzkkizzkkhAAAAAABdBdhhddhhhfubyyaaaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaaayzizkzzzzkBAAAAAABBBddhddhmmfbDnwyyaaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaayxziizkzzmkdAAAAABABdddhhhmccuDnwwwryaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaaayizzizkzkkhdAAAABBBBdhdhmmcfxCwwwwwwyaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaaaayzizziikzzzdAAAABBdddhhhmzxCwwvvvvwwryaaaaaaaaaaaaaaaaaaaaaa",
    "aaaaaayyzkzzzziiiiiiBhBBBBdhhkCCvvvvvvvvwwwrryaaaaaaaaaaaaaaaaaaaaaa",
    "aaaayyxzkkkzizixxuxxhkCCCCvvvvvvvvvvvvwwwrreyaaaaaaaaaaaaaaaaaaaaaaa",
    "aaayxizzzzkzixxCCvvvvvvvvvvvvvvvvvvwwwrrreDyaaaaaaaaaaaaaaaaaaaaaaaa",
    "ayyzzzizzzzzxCvvvvvvvvvvvvvvvvvwwwwrrreqDbubyaaaaaaaaaaaaaaaaaaaaaaa",
    "yzzkzziiiiizxDwwwvvvvvvvwwwwwwrrrreosDbbfufuyaaaaaaaaaaaaaaaaaaaaaaa",
    "zzkkkkixiiiiixuDneerrrrrrrreeostDuuufffffffffyaaaaaaaaaaaaaaaaaaaaaa",
    "zzzkkkziiiiiiiuubbDzmccccccfffcccccffcccccccccyaaaaaaaaaaaaaaaaaaaaa"
};
