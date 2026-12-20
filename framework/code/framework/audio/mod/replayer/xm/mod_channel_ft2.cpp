// ----------------------------------------------------------------
// File: mod_channel_ft2.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/math/math.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_channel_ft2.h"

// Period fraction -> Frequency used by XM files with linear periods
// Generated with: lutgen.py "int(8363*2**((4608.0-i)/768.0)+0.5)" 0 767 8
constexpr int32 FT2_LINEAR_FREQ_TABLE[768] = {
	535232,534749,534267,533785,533303,532822,532341,531861,
	531381,530902,530423,529945,529466,528989,528512,528035,
	527558,527083,526607,526132,525657,525183,524709,524236,
	523763,523291,522819,522347,521876,521405,520934,520465,
	519995,519526,519057,518589,518121,517654,517187,516720,
	516254,515788,515323,514858,514394,513930,513466,513003,
	512540,512078,511616,511154,510693,510232,509772,509312,
	508853,508394,507935,507477,507019,506561,506104,505648,
	505192,504736,504281,503826,503371,502917,502463,502010,
	501557,501105,500653,500201,499750,499299,498849,498399,
	497949,497500,497051,496602,496154,495707,495260,494813,
	494367,493921,493475,493030,492585,492141,491697,491253,
	490810,490367,489925,489483,489041,488600,488159,487719,
	487279,486839,486400,485961,485523,485085,484647,484210,
	483773,483337,482901,482465,482030,481595,481161,480727,
	480293,479860,479427,478994,478562,478130,477699,477268,
	476838,476407,475978,475548,475119,474691,474262,473834,
	473407,472980,472553,472127,471701,471275,470850,470426,
	470001,469577,469154,468730,468307,467885,467463,467041,
	466620,466199,465778,465358,464938,464519,464100,463681,
	463263,462845,462427,462010,461593,461177,460761,460345,
	459930,459515,459101,458686,458273,457859,457446,457033,
	456621,456209,455798,455386,454976,454565,454155,453745,
	453336,452927,452519,452110,451702,451295,450888,450481,
	450075,449669,449263,448858,448453,448048,447644,447240,
	446837,446434,446031,445628,445226,444825,444424,444023,
	443622,443222,442822,442423,442023,441625,441226,440828,
	440430,440033,439636,439240,438843,438447,438052,437657,
	437262,436867,436473,436080,435686,435293,434900,434508,
	434116,433725,433333,432942,432552,432162,431772,431382,
	430993,430604,430216,429828,429440,429052,428665,428279,
	427892,427506,427121,426735,426350,425966,425581,425198,
	424814,424431,424048,423665,423283,422901,422520,422139,
	421758,421377,420997,420617,420238,419859,419480,419102,
	418723,418346,417968,417591,417215,416838,416462,416086,
	415711,415336,414961,414587,414213,413839,413466,413093,
	412720,412348,411976,411604,411233,410862,410491,410121,
	409751,409381,409012,408643,408274,407906,407538,407171,
	406803,406436,406070,405703,405337,404972,404606,404241,
	403877,403512,403148,402784,402421,402058,401695,401333,
	400971,400609,400248,399887,399526,399166,398805,398446,
	398086,397727,397368,397010,396652,396294,395936,395579,
	395222,394866,394510,394154,393798,393443,393088,392733,
	392379,392025,391671,391318,390965,390612,390260,389908,
	389556,389205,388854,388503,388152,387802,387452,387103,
	386754,386405,386056,385708,385360,385012,384665,384318,
	383971,383625,383279,382933,382587,382242,381897,381553,
	381209,380865,380521,380178,379835,379492,379150,378808,
	378466,378125,377784,377443,377102,376762,376422,376083,
	375743,375404,375066,374727,374389,374052,373714,373377,
	373040,372704,372367,372032,371696,371361,371026,370691,
	370356,370022,369689,369355,369022,368689,368356,368024,
	367692,367360,367029,366698,366367,366036,365706,365376,
	365047,364717,364388,364060,363731,363403,363075,362748,
	362420,362094,361767,361440,361114,360789,360463,360138,
	359813,359489,359164,358840,358516,358193,357870,357547,
	357225,356902,356580,356259,355937,355616,355295,354975,
	354655,354335,354015,353696,353376,353058,352739,352421,
	352103,351785,351468,351151,350834,350518,350201,349886,
	349570,349255,348939,348625,348310,347996,347682,347368,
	347055,346742,346429,346117,345804,345492,345181,344869,
	344558,344247,343937,343627,343317,343007,342697,342388,
	342079,341771,341462,341154,340847,340539,340232,339925,
	339618,339312,339006,338700,338394,338089,337784,337479,
	337175,336871,336567,336263,335960,335657,335354,335052,
	334749,334447,334146,333844,333543,333242,332941,332641,
	332341,332041,331742,331442,331143,330845,330546,330248,
	329950,329652,329355,329058,328761,328464,328168,327872,
	327576,327281,326986,326691,326396,326101,325807,325513,
	325220,324926,324633,324340,324048,323755,323463,323171,
	322880,322589,322298,322007,321716,321426,321136,320846,
	320557,320268,319979,319690,319402,319114,318826,318538,
	318251,317964,317677,317390,317104,316818,316532,316247,
	315961,315676,315391,315107,314823,314539,314255,313971,
	313688,313405,313122,312840,312558,312276,311994,311713,
	311431,311150,310870,310589,310309,310029,309749,309470,
	309191,308912,308633,308355,308077,307799,307521,307244,
	306966,306690,306413,306136,305860,305584,305309,305033,
	304758,304483,304208,303934,303660,303386,303112,302839,
	302566,302293,302020,301747,301475,301203,300932,300660,
	300389,300118,299847,299577,299306,299036,298767,298497,
	298228,297959,297690,297421,297153,296885,296617,296350,
	296082,295815,295548,295282,295015,294749,294483,294218,
	293952,293687,293422,293157,292893,292629,292365,292101,
	291837,291574,291311,291048,290786,290523,290261,289999,
	289738,289476,289215,288954,288694,288433,288173,287913,
	287653,287394,287135,286876,286617,286358,286100,285842,
	285584,285326,285069,284812,284555,284298,284042,283785,
	283529,283273,283018,282763,282508,282253,281998,281744,
	281489,281236,280982,280728,280475,280222,279969,279717,
	279464,279212,278960,278709,278457,278206,277955,277704,
	277454,277204,276953,276704,276454,276205,275955,275706,
	275458,275209,274961,274713,274465,274217,273970,273723,
	273476,273229,272983,272737,272491,272245,271999,271754,
	271509,271264,271019,270774,270530,270286,270042,269799,
	269555,269312,269069,268826,268584,268342,268100,267858
};

// Note + Finetune -> Amiga period
constexpr int16 FT2_AMIGA_PERIOD_TABLE[12*10*16 + 16] = {
	29024,28912,28800,28704,28608,28496,28384,28288,28192,28096,28000,27888,27776,27680,27584,27488,
	27392,27296,27200,27104,27008,26912,26816,26720,26624,26528,26432,26336,26240,26144,26048,25952,
	25856,25760,25664,25568,25472,25392,25312,25216,25120,25024,24928,24848,24768,24672,24576,24480,
	24384,24304,24224,24144,24064,23968,23872,23792,23712,23632,23552,23456,23360,23280,23200,23120,
	23040,22960,22880,22784,22688,22608,22528,22448,22368,22288,22208,22128,22048,21968,21888,21792,
	21696,21648,21600,21520,21440,21360,21280,21200,21120,21040,20960,20896,20832,20752,20672,20576,
	20480,20416,20352,20288,20224,20160,20096,20016,19936,19872,19808,19728,19648,19584,19520,19424,
	19328,19280,19232,19168,19104,19024,18944,18880,18816,18752,18688,18624,18560,18480,18400,18320,
	18240,18192,18144,18080,18016,17952,17888,17824,17760,17696,17632,17568,17504,17440,17376,17296,
	17216,17168,17120,17072,17024,16960,16896,16832,16768,16704,16640,16576,16512,16464,16416,16336,
	16256,16208,16160,16112,16064,16000,15936,15872,15808,15760,15712,15648,15584,15536,15488,15424,
	15360,15312,15264,15216,15168,15104,15040,14992,14944,14880,14816,14768,14720,14672,14624,14568,
	14512,14456,14400,14352,14304,14248,14192,14144,14096,14048,14000,13944,13888,13840,13792,13744,
	13696,13648,13600,13552,13504,13456,13408,13360,13312,13264,13216,13168,13120,13072,13024,12976,
	12928,12880,12832,12784,12736,12696,12656,12608,12560,12512,12464,12424,12384,12336,12288,12240,
	12192,12152,12112,12072,12032,11984,11936,11896,11856,11816,11776,11728,11680,11640,11600,11560,
	11520,11480,11440,11392,11344,11304,11264,11224,11184,11144,11104,11064,11024,10984,10944,10896,
	10848,10824,10800,10760,10720,10680,10640,10600,10560,10520,10480,10448,10416,10376,10336,10288,
	10240,10208,10176,10144,10112,10080,10048,10008, 9968, 9936, 9904, 9864, 9824, 9792, 9760, 9712,
	 9664, 9640, 9616, 9584, 9552, 9512, 9472, 9440, 9408, 9376, 9344, 9312, 9280, 9240, 9200, 9160,
	 9120, 9096, 9072, 9040, 9008, 8976, 8944, 8912, 8880, 8848, 8816, 8784, 8752, 8720, 8688, 8648,
	 8608, 8584, 8560, 8536, 8512, 8480, 8448, 8416, 8384, 8352, 8320, 8288, 8256, 8232, 8208, 8168,
	 8128, 8104, 8080, 8056, 8032, 8000, 7968, 7936, 7904, 7880, 7856, 7824, 7792, 7768, 7744, 7712,
	 7680, 7656, 7632, 7608, 7584, 7552, 7520, 7496, 7472, 7440, 7408, 7384, 7360, 7336, 7312, 7284,
	 7256, 7228, 7200, 7176, 7152, 7124, 7096, 7072, 7048, 7024, 7000, 6972, 6944, 6920, 6896, 6872,
	 6848, 6824, 6800, 6776, 6752, 6728, 6704, 6680, 6656, 6632, 6608, 6584, 6560, 6536, 6512, 6488,
	 6464, 6440, 6416, 6392, 6368, 6348, 6328, 6304, 6280, 6256, 6232, 6212, 6192, 6168, 6144, 6120,
	 6096, 6076, 6056, 6036, 6016, 5992, 5968, 5948, 5928, 5908, 5888, 5864, 5840, 5820, 5800, 5780,
	 5760, 5740, 5720, 5696, 5672, 5652, 5632, 5612, 5592, 5572, 5552, 5532, 5512, 5492, 5472, 5448,
	 5424, 5412, 5400, 5380, 5360, 5340, 5320, 5300, 5280, 5260, 5240, 5224, 5208, 5188, 5168, 5144,
	 5120, 5104, 5088, 5072, 5056, 5040, 5024, 5004, 4984, 4968, 4952, 4932, 4912, 4896, 4880, 4856,
	 4832, 4820, 4808, 4792, 4776, 4756, 4736, 4720, 4704, 4688, 4672, 4656, 4640, 4620, 4600, 4580,
	 4560, 4548, 4536, 4520, 4504, 4488, 4472, 4456, 4440, 4424, 4408, 4392, 4376, 4360, 4344, 4324,
	 4304, 4292, 4280, 4268, 4256, 4240, 4224, 4208, 4192, 4176, 4160, 4144, 4128, 4116, 4104, 4084,
	 4064, 4052, 4040, 4028, 4016, 4000, 3984, 3968, 3952, 3940, 3928, 3912, 3896, 3884, 3872, 3856,
	 3840, 3828, 3816, 3804, 3792, 3776, 3760, 3748, 3736, 3720, 3704, 3692, 3680, 3668, 3656, 3642,
	 3628, 3614, 3600, 3588, 3576, 3562, 3548, 3536, 3524, 3512, 3500, 3486, 3472, 3460, 3448, 3436,
	 3424, 3412, 3400, 3388, 3376, 3364, 3352, 3340, 3328, 3316, 3304, 3292, 3280, 3268, 3256, 3244,
	 3232, 3220, 3208, 3196, 3184, 3174, 3164, 3152, 3140, 3128, 3116, 3106, 3096, 3084, 3072, 3060,
	 3048, 3038, 3028, 3018, 3008, 2996, 2984, 2974, 2964, 2954, 2944, 2932, 2920, 2910, 2900, 2890,
	 2880, 2870, 2860, 2848, 2836, 2826, 2816, 2806, 2796, 2786, 2776, 2766, 2756, 2746, 2736, 2724,
	 2712, 2706, 2700, 2690, 2680, 2670, 2660, 2650, 2640, 2630, 2620, 2612, 2604, 2594, 2584, 2572,
	 2560, 2552, 2544, 2536, 2528, 2520, 2512, 2502, 2492, 2484, 2476, 2466, 2456, 2448, 2440, 2428,
	 2416, 2410, 2404, 2396, 2388, 2378, 2368, 2360, 2352, 2344, 2336, 2328, 2320, 2310, 2300, 2290,
	 2280, 2274, 2268, 2260, 2252, 2244, 2236, 2228, 2220, 2212, 2204, 2196, 2188, 2180, 2172, 2162,
	 2152, 2146, 2140, 2134, 2128, 2120, 2112, 2104, 2096, 2088, 2080, 2072, 2064, 2058, 2052, 2042,
	 2032, 2026, 2020, 2014, 2008, 2000, 1992, 1984, 1976, 1970, 1964, 1956, 1948, 1942, 1936, 1928,
	 1920, 1914, 1908, 1902, 1896, 1888, 1880, 1874, 1868, 1860, 1852, 1846, 1840, 1834, 1828, 1821,
	 1814, 1807, 1800, 1794, 1788, 1781, 1774, 1768, 1762, 1756, 1750, 1743, 1736, 1730, 1724, 1718,
	 1712, 1706, 1700, 1694, 1688, 1682, 1676, 1670, 1664, 1658, 1652, 1646, 1640, 1634, 1628, 1622,
	 1616, 1610, 1604, 1598, 1592, 1587, 1582, 1576, 1570, 1564, 1558, 1553, 1548, 1542, 1536, 1530,
	 1524, 1519, 1514, 1509, 1504, 1498, 1492, 1487, 1482, 1477, 1472, 1466, 1460, 1455, 1450, 1445,
	 1440, 1435, 1430, 1424, 1418, 1413, 1408, 1403, 1398, 1393, 1388, 1383, 1378, 1373, 1368, 1362,
	 1356, 1353, 1350, 1345, 1340, 1335, 1330, 1325, 1320, 1315, 1310, 1306, 1302, 1297, 1292, 1286,
	 1280, 1276, 1272, 1268, 1264, 1260, 1256, 1251, 1246, 1242, 1238, 1233, 1228, 1224, 1220, 1214,
	 1208, 1205, 1202, 1198, 1194, 1189, 1184, 1180, 1176, 1172, 1168, 1164, 1160, 1155, 1150, 1145,
	 1140, 1137, 1134, 1130, 1126, 1122, 1118, 1114, 1110, 1106, 1102, 1098, 1094, 1090, 1086, 1081,
	 1076, 1073, 1070, 1067, 1064, 1060, 1056, 1052, 1048, 1044, 1040, 1036, 1032, 1029, 1026, 1021,
	 1016, 1013, 1010, 1007, 1004, 1000,  996,  992,  988,  985,  982,  978,  974,  971,  968,  964,
	  960,  957,  954,  951,  948,  944,  940,  937,  934,  930,  926,  923,  920,  917,  914,  910,
	  907,  903,  900,  897,  894,  890,  887,  884,  881,  878,  875,  871,  868,  865,  862,  859,
	  856,  853,  850,  847,  844,  841,  838,  835,  832,  829,  826,  823,  820,  817,  814,  811,
	  808,  805,  802,  799,  796,  793,  791,  788,  785,  782,  779,  776,  774,  771,  768,  765,
	  762,  759,  757,  754,  752,  749,  746,  743,  741,  738,  736,  733,  730,  727,  725,  722,
	  720,  717,  715,  712,  709,  706,  704,  701,  699,  696,  694,  691,  689,  686,  684,  681,
	  678,  676,  675,  672,  670,  667,  665,  662,  660,  657,  655,  653,  651,  648,  646,  643,
	  640,  638,  636,  634,  632,  630,  628,  625,  623,  621,  619,  616,  614,  612,  610,  607,
	  604,  602,  601,  599,  597,  594,  592,  590,  588,  586,  584,  582,  580,  577,  575,  572,
	  570,  568,  567,  565,  563,  561,  559,  557,  555,  553,  551,  549,  547,  545,  543,  540,
	  538,  536,  535,  533,  532,  530,  528,  526,  524,  522,  520,  518,  516,  514,  513,  510,
	  508,  506,  505,  503,  502,  500,  498,  496,  494,  492,  491,  489,  487,  485,  484,  482,
	  480,  478,  477,  475,  474,  472,  470,  468,  467,  465,  463,  461,  460,  458,  457,  455,
	  453,  451,  450,  448,  447,  445,  443,  441,  440,  438,  437,  435,  434,  432,  431,  429,
	  428,  426,  425,  423,  422,  420,  419,  417,  416,  414,  413,  411,  410,  408,  407,  405,
	  404,  402,  401,  399,  398,  396,  395,  393,  392,  390,  389,  388,  387,  385,  384,  382,
	  381,  379,  378,  377,  376,  374,  373,  371,  370,  369,  368,  366,  365,  363,  362,  361,
	  360,  358,  357,  355,  354,  353,  352,  350,  349,  348,  347,  345,  344,  343,  342,  340,
	  339,  338,  337,  336,  335,  333,  332,  331,  330,  328,  327,  326,  325,  324,  323,  321,
	  320,  319,  318,  317,  316,  315,  314,  312,  311,  310,  309,  308,  307,  306,  305,  303,
	  302,  301,  300,  299,  298,  297,  296,  295,  294,  293,  292,  291,  290,  288,  287,  286,
	  285,  284,  283,  282,  281,  280,  279,  278,  277,  276,  275,  274,  273,  272,  271,  270,
	  269,  268,  267,  266,  266,  265,  264,  263,  262,  261,  260,  259,  258,  257,  256,  255,
	  254,  253,  252,  251,  251,  250,  249,  248,  247,  246,  245,  244,  243,  242,  242,  241,
	  240,  239,  238,  237,  237,  236,  235,  234,  233,  232,  231,  230,  230,  229,  228,  227,
	  227,  226,  225,  224,  223,  222,  222,  221,  220,  219,  219,  218,  217,  216,  215,  214,
	  214,  213,  212,  211,  211,  210,  209,  208,  208,  207,  206,  205,  205,  204,  203,  202,
	  202,  201,  200,  199,  199,  198,  198,  197,  196,  195,  195,  194,  193,  192,  192,  191,
	  190,  189,  189,  188,  188,  187,  186,  185,  185,  184,  184,  183,  182,  181,  181,  180,
	  180,  179,  179,  178,  177,  176,  176,  175,  175,  174,  173,  172,  172,  171,  171,  170,
	  169,  169,  169,  168,  167,  166,  166,  165,  165,  164,  164,  163,  163,  162,  161,  160,
	  160,  159,  159,  158,  158,  157,  157,  156,  156,  155,  155,  154,  153,  152,  152,  151,
	  151,  150,  150,  149,  149,  148,  148,  147,  147,  146,  146,  145,  145,  144,  144,  143,
	  142,  142,  142,  141,  141,  140,  140,  139,  139,  138,  138,  137,  137,  136,  136,  135,
	  134,  134,  134,  133,  133,  132,  132,  131,  131,  130,  130,  129,  129,  128,  128,  127,
	  127,  126,  126,  125,  125,  124,  124,  123,  123,  123,  123,  122,  122,  121,  121,  120,
	  120,  119,  119,  118,  118,  117,  117,  117,  117,  116,  116,  115,  115,  114,  114,  113,
	  113,  112,  112,  112,  112,  111,  111,  110,  110,  109,  109,  108,  108,  108,  108,  107,
	  107,  106,  106,  105,  105,  105,  105,  104,  104,  103,  103,  102,  102,  102,  102,  101,
	  101,  100,  100,   99,   99,   99,   99,   98,   98,   97,   97,   97,   97,   96,   96,   95,
	   95,   95,   95,   94,   94,   93,   93,   93,   93,   92,   92,   91,   91,   91,   91,   90,
	   90,   89,   89,   89,   89,   88,   88,   87,   87,   87,   87,   86,   86,   85,   85,   85,
	   85,   84,   84,   84,   84,   83,   83,   82,   82,   82,   82,   81,   81,   81,   81,   80,
	   80,   79,   79,   79,   79,   78,   78,   78,   78,   77,   77,   77,   77,   76,   76,   75,
	   75,   75,   75,   75,   75,   74,   74,   73,   73,   73,   73,   72,   72,   72,   72,   71,
	   71,   71,   71,   70,   70,   70,   70,   69,   69,   69,   69,   68,   68,   68,   68,   67,
	   67,   67,   67,   66,   66,   66,   66,   65,   65,   65,   65,   64,   64,   64,   64,   63,
	   63,   63,   63,   63,   63,   62,   62,   62,   62,   61,   61,   61,   61,   60,   60,   60,
	   60,   60,   60,   59,   59,   59,   59,   58,   58,   58,   58,   57,   57,   57,   57,   57,
	   57,   56,   56,   56,   56,   55,   55,   55,   55,   55,   55,   54,   54,   54,   54,   53,
	   53,   53,   53,   53,   53,   52,   52,   52,   52,   52,   52,   51,   51,   51,   51,   50,
	   50,   50,   50,   50,   50,   49,   49,   49,   49,   49,   49,   48,   48,   48,   48,   48,
	   48,   47,   47,   47,   47,   47,   47,   46,   46,   46,   46,   46,   46,   45,   45,   45,
	   45,   45,   45,   44,   44,   44,   44,   44,   44,   43,   43,   43,   43,   43,   43,   42,
	   42,   42,   42,   42,   42,   42,   42,   41,   41,   41,   41,   41,   41,   40,   40,   40,
	   40,   40,   40,   39,   39,   39,   39,   39,   39,   39,   39,   38,   38,   38,   38,   38,
	   38,   38,   38,   37,   37,   37,   37,   37,   37,   36,   36,   36,   36,   36,   36,   36,
	   36,   35,   35,   35,   35,   35,   35,   35,   35,   34,   34,   34,   34,   34,   34,   34,
	   34,   33,   33,   33,   33,   33,   33,   33,   33,   32,   32,   32,   32,   32,   32,   32,
	   32,   32,   32,   31,   31,   31,   31,   31,   31,   31,   31,   30,   30,   30,   30,   30,
	   30,   30,   30,   30,   30,   29,   29,   29,   29,   29,   29,   29,   29,   29,   29,   43,
	   57,   56,   56,   56,   56,   55,   55,   55,   55,   55,   55,   54,   54,   54,   54,   54
};

// Panning -> 16.16 gain
// Generated with: lutgen.py "round(65536 * sqrt(i / 256))" 0 256 8 --cols
constexpr uint32 FT2_PANNING_TABLE[257] = {
		0, 4096, 5793, 7094, 8192, 9159,10033,10837,
	11585,12288,12953,13585,14189,14768,15326,15864,
	16384,16888,17378,17854,18318,18770,19212,19644,
	20066,20480,20886,21283,21674,22058,22435,22806,
	23170,23530,23884,24232,24576,24915,25249,25580,
	25905,26227,26545,26859,27170,27477,27780,28081,
	28378,28672,28963,29251,29537,29819,30099,30377,
	30652,30924,31194,31462,31727,31991,32252,32511,
	32768,33023,33276,33527,33776,34024,34270,34514,
	34756,34996,35235,35472,35708,35942,36175,36406,
	36636,36864,37091,37316,37540,37763,37985,38205,
	38424,38642,38858,39073,39287,39500,39712,39923,
	40132,40341,40548,40755,40960,41164,41368,41570,
	41771,41972,42171,42369,42567,42763,42959,43154,
	43348,43541,43733,43925,44115,44305,44494,44682,
	44869,45056,45242,45427,45611,45795,45977,46160,
	46341,46522,46702,46881,47059,47237,47415,47591,
	47767,47942,48117,48291,48465,48637,48809,48981,
	49152,49322,49492,49661,49830,49998,50166,50332,
	50499,50665,50830,50995,51159,51323,51486,51649,
	51811,51972,52134,52294,52454,52614,52773,52932,
	53090,53248,53405,53562,53719,53874,54030,54185,
	54340,54494,54647,54801,54954,55106,55258,55410,
	55561,55712,55862,56012,56162,56311,56459,56608,
	56756,56903,57051,57198,57344,57490,57636,57781,
	57926,58071,58215,58359,58503,58646,58789,58931,
	59073,59215,59357,59498,59639,59779,59919,60059,
	60199,60338,60477,60615,60753,60891,61029,61166,
	61303,61440,61576,61712,61848,61984,62119,62254,
	62388,62523,62657,62790,62924,63057,63190,63323,
	63455,63587,63719,63850,63982,64113,64243,64374,
	64504,64634,64763,64893,65022,65151,65279,65408,
	65536
};

// Position -> Value of the instrument auto vibrato sine
// Formula: 64 * sin(i * 2 * PI / 256.0f)
constexpr int8 FT2_AUTO_VIBRATO_SINE_TABLE[256] = {
	0,  2,  3,  5,  6,  8,  9,  11, 12, 14, 16, 17, 19, 20, 22, 23,
	24, 26, 27, 29, 30, 32, 33, 34, 36, 37, 38, 39, 41, 42, 43, 44,
	45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 56, 57, 58, 59,
	59, 60, 60, 61, 61, 62, 62, 62, 63, 63, 63, 64, 64, 64, 64, 64,
	64, 64, 64, 64, 64, 64, 63, 63, 63, 62, 62, 62, 61, 61, 60, 60,
	59, 59, 58, 57, 56, 56, 55, 54, 53, 52, 51, 50, 49, 48, 47, 46,
	45, 44, 43, 42, 41, 39, 38, 37, 36, 34, 33, 32, 30, 29, 27, 26,
	24, 23, 22, 20, 19, 17, 16, 14, 12, 11, 9,  8,  6,  5,  3,  2,
	0,  -2, -3, -5, -6, -8, -9, -11,-12,-14,-16,-17,-19,-20,-22,-23,
	-24,-26,-27,-29,-30,-32,-33,-34,-36,-37,-38,-39,-41,-42,-43,-44,
	-45,-46,-47,-48,-49,-50,-51,-52,-53,-54,-55,-56,-56,-57,-58,-59,
	-59,-60,-60,-61,-61,-62,-62,-62,-63,-63,-63,-64,-64,-64,-64,-64,
	-64,-64,-64,-64,-64,-64,-63,-63,-63,-62,-62,-62,-61,-61,-60,-60,
	-59,-59,-58,-57,-56,-56,-55,-54,-53,-52,-51,-50,-49,-48,-47,-46,
	-45,-44,-43,-42,-41,-39,-38,-37,-36,-34,-33,-32,-30,-29,-27,-26,
	-24,-23,-22,-20,-19,-17,-16,-14,-12,-11,-9, -8, -6, -5, -3, -2
};

// ----------------------------------------------------------------
// Function:	Retrig
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::LEnvelopeState::Retrig()
{
	m_Counter = 0xFFFF;
	m_iPoint = 0;
}

// ----------------------------------------------------------------
// Function:	KeyOff
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::LEnvelopeState::KeyOff(const FModuleInstrument::LEnvelope& Envelope)
{
	const uint16 X = Envelope.m_aPoints[m_iPoint].x;
	if (m_Counter >= X)
		m_Counter = uint16(X - 1);
}

// ----------------------------------------------------------------
// Function:	SetPosition
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::LEnvelopeState::SetPosition(const FModuleInstrument::LEnvelope& Envelope, const int Tick)
{
	const FModuleInstrument::LEnvelopePoint* aPoints = Envelope.m_aPoints;
	m_Counter = uint16(Tick - 1);

	// Find the point before the first point past the tick. FT2 compares the ticks signed and never compares with the first point
	int iPoint = 0;
	bool bStopAtPoint = true;
	for (int i = 1; i < Envelope.m_nPoints; i++)
	{
		if (Tick < int16(aPoints[i].x))
		{
			iPoint = i - 1;

			// FT2 keeps the amplitude and slope when the tick is on the point and stops at the point when the ticks do not increase
			const int16 PointTick = int16(Tick - int16(aPoints[iPoint].x));
			if (PointTick == 0)
			{
				bStopAtPoint = false;
			}
			else if (int16(aPoints[i].x) > int16(aPoints[iPoint].x))
			{
				m_Slope = int16((int8(aPoints[i].y - aPoints[iPoint].y) << 8) / int16(aPoints[i].x - aPoints[iPoint].x));
				m_Amplitude = int16(m_Slope * int16(PointTick - 1) + (int8(aPoints[iPoint].y) << 8));
				iPoint = i;
				bStopAtPoint = false;
			}

			break;
		}

		iPoint = i;
	}

	if (bStopAtPoint)
	{
		m_Slope = 0;
		m_Amplitude = int16(int8(aPoints[iPoint].y) << 8);
	}

	m_iPoint = uint8(iPoint);
}

// ----------------------------------------------------------------
// Function:	Tick
// Description:	N/A
// ----------------------------------------------------------------
int16 FModuleChannel_FT2::LEnvelopeState::Tick(const FModuleInstrument::LEnvelope& Envelope, const bool bSustainActive)
{
	const FModuleInstrument::LEnvelopePoint* aPoints = Envelope.m_aPoints;
	const bool bSustain = Envelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_SUSTAIN;

	if (++m_Counter == aPoints[m_iPoint].x)
	{
		int iPoint = m_iPoint;
		m_Amplitude = int16(int8(aPoints[iPoint].y) << 8);

		// Loop. FT2 leaves the loop after key off when the sustain point is on the loop end
		if ((Envelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_LOOP) && iPoint == Envelope.m_iLoopEnd && (!bSustain || iPoint != Envelope.m_iSustainStart || bSustainActive))
		{
			iPoint = Envelope.m_iLoopStart;
			m_Counter = aPoints[iPoint].x;
			m_Amplitude = int16(int8(aPoints[iPoint].y) << 8);
		}

		// Run toward the next point unless there is none or the sustain point holds
		m_Slope = 0;
		if (iPoint + 1 < Envelope.m_nPoints && !(bSustain && bSustainActive && iPoint == Envelope.m_iSustainStart))
		{
			m_iPoint = uint8(iPoint + 1);
			if (int16(aPoints[iPoint + 1].x) > int16(aPoints[iPoint].x))
			{
				m_Slope = int16((int8(aPoints[iPoint + 1].y - aPoints[iPoint].y) << 8) / int16(aPoints[iPoint + 1].x - aPoints[iPoint].x));

				// FT2 does not range check the value of the point it runs from
				return m_Amplitude;
			}
		}
	}

	m_Amplitude = int16(m_Amplitude + m_Slope);

	// FT2 tests the high byte unsigned and holds a value above 64 at 64 or at 0 when it went below 0
	const uint8 HighByte = uint8(uint16(m_Amplitude) >> 8);
	if (HighByte <= 64)
		return m_Amplitude;

	m_Slope = 0;

	return int16(HighByte <= 160 ? 64 << 8 : 0);
}

// ----------------------------------------------------------------
// Function:	FModuleChannel_FT2
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_FT2::FModuleChannel_FT2(FModuleSequencer_FT2* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_PrevEffect = m_Note.m_Effect;
	m_PrevEffectParam = m_Note.m_EffectParam;
	m_Note = Note;

	// Instrument number
	if (m_Note.m_iInstrument != -1)
		m_iLastInstrument = m_Note.m_iInstrument;

	// FT2 updates the instrument number but leaves the note to the delay tick
	if (IsNoteDelay())
	{
		InitNoteDelay(pState);
		return;
	}

	int NotePeriod = 0;

	// Note number, FT2 ignores it on a K00 row
	const bool bKeyOffEffect = IsKeyOffEffect();
	if (m_Note.m_NoteNumber != -1 && m_Note.m_NoteNumber != F_MOD_NOTE_KEY_OFF && !bKeyOffEffect)
		NotePeriod = HandleNewNote(m_Note.m_NoteNumber, IsTonePortamento());

	// FT2 starts the last note on an E90 row without a note before an instrument number resets the volume
	if (m_Note.m_NoteNumber == -1 && m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.m_EffectParam == 0x90)
		RetrigNote();

	// Handle Key Off
	if (IsKeyOffNote() || bKeyOffEffect)
	{
		KeyOff();

		if (m_Note.m_iInstrument != -1)
			RetrigVolume();
	}
	else if (m_Note.m_iInstrument != -1)
	{
		ResetInstrument();
	}

	// Effects
	InitEffects(pState, NotePeriod);
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	Only on tick > 0
// ----------------------------------------------------------------
void FModuleChannel_FT2::ProcessEffects(FModuleState* pState)
{
	const uint8 Effect = m_Note.m_Effect;
	const uint8 EffectParam = m_Note.m_EffectParam;
	const uint8 EffectParamX = EffectParam >> 4;
	const uint8 EffectParamY = EffectParam & 0xF;
	const uint8 VolumeColumn = m_Note.m_VolumeColumn;

	const int Tick = pState->GetTick();

	// FT2 stores the effect memory here and not on tick 0 so a row at speed 1 leaves it alone
	if (VolumeColumn)
	{
		switch (VolumeColumn >> 4)
		{
			// FT2 has no memory for the volume column volume slides
			case VOLCOL_VOLUME_SLIDE_DOWN:
				SetVolume(GetVolume() - (VolumeColumn & 0xF));
				break;

			case VOLCOL_VOLUME_SLIDE_UP:
				SetVolume(GetVolume() + (VolumeColumn & 0xF));
				break;

			case VOLCOL_VIBRATO:
				InitVibrato(0, VolumeColumn & 0xF);
				UpdateVibrato();
				break;

			// FT2 has no memory for the volume column panning slides
			case VOLCOL_PANNING_SLIDE_LEFT:
			{
				// FT2 bug: a parameter of 0 sets the panning to 0
				const int Speed = VolumeColumn & 0xF;
				SetPanning(Speed != 0 ? GetPanning() - Speed : 0);
				break;
			}

			case VOLCOL_PANNING_SLIDE_RIGHT:
				SetPanning(GetPanning() + (VolumeColumn & 0xF));
				break;

			case VOLCOL_TONE_PORTA:
				UpdateTonePorta();
				break;
		}
	}

	if (Effect != 0 || EffectParam != 0)
	{
		switch (m_Note.m_Effect)
		{
			case EFFECT_ARPEGGIO:
				DoArpeggio(pState);
				break;

			case EFFECT_PORTA_UP:
				InitPortaUp(EffectParam);
				UpdatePortaUp();
				break;

			case EFFECT_PORTA_DOWN:
				InitPortaDown(EffectParam);
				UpdatePortaDown();
				break;

			case EFFECT_TONE_PORTA:
				UpdateTonePorta();
				break;

			case EFFECT_VIBRATO:
				// FT2 sets vibrato parameters on every tick after the volume column vibrato
				InitVibrato(EffectParamX, EffectParamY);
				UpdateVibrato();
				break;

			case EFFECT_VOLSLIDE_TONE_PORTA:
				InitVolumeSlide(EffectParamX, EffectParamY);
				UpdateVolumeSlide();
				UpdateTonePorta();
				break;

			case EFFECT_VOLSLIDE_VIBRATO:
				InitVolumeSlide(EffectParamX, EffectParamY);
				UpdateVolumeSlide();
				UpdateVibrato();
				break;

			case EFFECT_TREMOLO:
				InitTremolo(EffectParamX, EffectParamY);
				UpdateTremolo();
				break;

			case EFFECT_VOLUME_SLIDE:
				InitVolumeSlide(EffectParamX, EffectParamY);
				UpdateVolumeSlide();
				break;

			case EFFECT_E_COMMANDS:
				switch (EffectParamX)
				{
					case EFFECT_E_RETRIG:
						if (EffectParamY && Tick % EffectParamY == 0)
						{
							RetrigNote();

							// FT2 also retriggers envelopes, auto vibrato and effect waveforms
							RetrigEnvelopeVibrato();
						}
						break;

					case EFFECT_E_NOTE_CUT:
						DoNoteCut(EffectParamY, Tick);
						break;

					case EFFECT_E_NOTE_DELAY:
						if (EffectParamY > 0)
							DoNoteDelay(pState, EffectParamY);
						break;
				}
				break;

			case EFFECT_GLOBAL_VOLUME_SLIDE:
				InitGlobalVolumeSlide(EffectParamX, EffectParamY);
				UpdateGlobalVolumeSlide(pState);
				break;

			case EFFECT_KEY_OFF:
				// FT2 only compares the lower 5 bits and also runs this on tick 0 of rows repeated by pattern delay
				if (Tick == (EffectParam & 31))
					KeyOff();
				break;

			case EFFECT_PANNING_SLIDE:
				InitPanSlide(EffectParamX, EffectParamY);
				UpdatePanSlide();
				break;

			case EFFECT_MULTI_RETRIG:
				UpdateMultiRetrig();
				break;

			case EFFECT_TREMOR:
				InitTremor(EffectParamX, EffectParamY);
				UpdateTremor();
				break;
		}
	}

	// Instrument
	ProcessInstrument(pState);
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const uint64 FinalVolume = m_FadeOutVolume * m_EnvelopeVolume * FClamp(GetVolume() + GetVolumeAdd(), 0, 64) >> 15;
	const uint8 FinalPanning = uint8(GetPanning() + (int16(m_EnvelopePanning - (32 << 8)) * (128 - FMath::Abs(GetPanning() - 128)) >> 13));
	const int VolumeL = int(FinalVolume * uint64(FT2_PANNING_TABLE[256 - FinalPanning]) >> 16);
	const int VolumeR = int(FinalVolume * uint64(FT2_PANNING_TABLE[FinalPanning]) >> 16);

	rVolumeL = VolumeL * m_MixerGlobalVolume >> 6;
	rVolumeR = VolumeR * m_MixerGlobalVolume >> 6;
}

// ----------------------------------------------------------------
// Function:	ComputeFinalFrequency
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_FT2::ComputeFinalFrequency() const
{
	const int Period = ComputeFinalPeriod();

	if (Period == 0)
		return 0;

	if (HasSongFlag(FLAG_LINEAR_FREQUENCY_TABLE))
	{
		// FT2 computes the frequency from 9216 - Period in 16 bits, so periods above 9216 wrap around
		const uint16 InvPeriod = uint16(12*192*4 - Period);
		const int Octave = (14 - InvPeriod / 768) & 31;
		const int Fraction = InvPeriod % 768;
		const int Frequency = Fraction ? FT2_LINEAR_FREQ_TABLE[768 - Fraction] << 3 : FT2_LINEAR_FREQ_TABLE[0] << 2;

		return Frequency >> Octave;
	}
	else
	{
		return 8363*1712 / Period;
	}
}

// ----------------------------------------------------------------
// Function:	LatchMixerGlobalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::LatchMixerGlobalVolume(const bool bGlobalVolumeChanged)
{
	// FT2 sends the global volume to the mixer only with a volume update
	if (bGlobalVolumeChanged || HasMixerChange(F_MOD_MIXERCHANGE_VOLUME))
		m_MixerGlobalVolume = m_GlobalVolume;
}

// ----------------------------------------------------------------
// Function:	HandleNewNote
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_FT2::HandleNewNote(int NoteNumber, bool bTonePorta)
{
	if (!bTonePorta)
	{
		// FT2 remembers the note for retriggers and note delays without a note
		m_LastNoteNumber = int8(NoteNumber);

		if (!IsValidNote(m_iLastInstrument, NoteNumber))
		{
			ClearActiveInstrumentSample();
			StopVoice();
			return 0;
		}

		// Update instrument and sample
		SetActiveInstrumentSampleFromNote(m_iLastInstrument, NoteNumber);

		// Update fine-tune
		if (m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_SET_FINETUNE)
			m_LastFineTune = int8((m_Note.GetEffectParamY() << 4) - 128);
		else
			m_LastFineTune = int8(GetActiveSample()->m_FineTune);
	}

	if (GetActiveSample())
	{
		// FT2 starts a note up to 118 but takes a tone portamento target up to the end of the period table
		const int AbsoluteNoteNumber = NoteNumber + int(GetActiveSample()->m_RelativeNote);
		const int MaxNoteNumber = bTonePorta ? (m_LastFineTune < 0 ? 120 : 119) : 118;
		if (AbsoluteNoteNumber < -1 || AbsoluteNoteNumber > MaxNoteNumber)
			return 0; // Note out of range

		// FT2 starts the sample on note number -1 and update volume but keeps the period and sets no tone portamento target
		if (AbsoluteNoteNumber == -1)
		{
			if (!bTonePorta)
			{
				RetrigVoice();
				FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
			}

			return 0;
		}

		const int NotePeriod = ComputeNotePeriod(AbsoluteNoteNumber, m_LastFineTune);

		if (!IsValidNote(m_iLastInstrument, NoteNumber))
			return NotePeriod;

		if (!bTonePorta)
		{
			// Trig note
			SetPeriod(NotePeriod);
			SetPeriodAdd(0);
			RetrigVoice();
			FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
		}

		return NotePeriod;
	}

	return ComputeNotePeriod(NoteNumber, m_LastFineTune);
}

// ----------------------------------------------------------------
// Function:	RetrigNote
// Description:	Start the last note again for E90, E9x and Rxy
// ----------------------------------------------------------------
void FModuleChannel_FT2::RetrigNote()
{
	// FT2 uses the current instrument and the sample finetune, which drops any portamento, vibrato and E5x
	if (m_LastNoteNumber != -1)
		HandleNewNote(m_LastNoteNumber, false);
}

// ----------------------------------------------------------------
// Function:	ProcessInstrument
// Description:	Envelopes, Fade Out, Vibrato
// ----------------------------------------------------------------
void FModuleChannel_FT2::ProcessInstrument(const FModuleState* pState)
{
	// FT2 reads the global volume here for each channel in turn, so a change reaches earlier channels on their next volume update
	const uint8 GlobalVolume = uint8(pState->GetGlobalVolume());
	const bool bGlobalVolumeChanged = m_GlobalVolume != GlobalVolume;
	m_GlobalVolume = GlobalVolume;

	const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
	if (!pInstrument)
		return;

	// FT2 updates the volume on every tick while the volume envelope is on or the key is off
	if (bGlobalVolumeChanged && (pInstrument->HasVolumeEnvelope() || m_bKeyOff))
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);

	// Vibrato
	if (pInstrument->m_Vibrato.m_Depth > 0)
		ProcessInstrumentVibrato();
	else
		SetPeriodAdd2(0);

	// Volume Fade Out
	if (m_bKeyOff && m_FadeOutVolume && m_FadeOutSpeed)
	{
		if (m_FadeOutVolume > m_FadeOutSpeed)
			m_FadeOutVolume -= m_FadeOutSpeed;
		else
			m_FadeOutVolume = 0;

		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	// Envelopes. FT2 steps through the points of the active instrument, which a note switching instrument without retriggering can change
	// FT2 uses a full volume and centered panning for an instrument without the envelope
	const uint8 EnvelopeVolume = pInstrument->HasVolumeEnvelope() ? uint8(m_VolumeEnvelope.Tick(pInstrument->m_VolumeEnvelope, !m_bKeyOff) >> 8) : 64;
	if (m_EnvelopeVolume != EnvelopeVolume)
	{
		m_EnvelopeVolume = EnvelopeVolume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	const int16 EnvelopePanning = pInstrument->HasPanningEnvelope() ? m_PanningEnvelope.Tick(pInstrument->m_PanningEnvelope, !m_bKeyOff) : int16(32 << 8);
	if (m_EnvelopePanning != EnvelopePanning)
	{
		m_EnvelopePanning = EnvelopePanning;
		FlagMixerChange(F_MOD_MIXERCHANGE_PANNING);
	}
}

// ----------------------------------------------------------------
// Function:	ProcessInstrumentVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::ProcessInstrumentVibrato()
{
	const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
	const int VibDepth = pInstrument->m_Vibrato.m_Depth;

	// Sweep the amplitude up to the depth while the key is held
	// FT2 uses the sweep step alone as amplitude after key off
	uint16 Amplitude = m_InstVibAmp;
	if (m_InstVibSweep > 0)
	{
		Amplitude = m_InstVibSweep;
		if (!m_bKeyOff)
		{
			Amplitude = uint16(Amplitude + m_InstVibAmp);
			if ((Amplitude >> 8) > VibDepth)
			{
				Amplitude = uint16(VibDepth << 8);
				m_InstVibSweep = 0;
			}

			m_InstVibAmp = Amplitude;
		}
	}

	// FT2 advances the position before reading the wave
	m_InstVibPosition = uint8(m_InstVibPosition + pInstrument->m_Vibrato.m_Rate);

	int Vibrato;
	switch (pInstrument->m_Vibrato.m_Type)
	{
		case 1: // Square
			Vibrato = m_InstVibPosition > 127 ? 64 : -64;
			break;
		case 2: // Ramp up
			Vibrato = (((m_InstVibPosition >> 1) + 64) & 127) - 64;
			break;
		case 3: // Ramp down
			Vibrato = ((-(m_InstVibPosition >> 1) + 64) & 127) - 64;
			break;
		default: // Sine
			Vibrato = -FT2_AUTO_VIBRATO_SINE_TABLE[m_InstVibPosition];
			break;
	}

	SetPeriodAdd2(int16(Vibrato << 2) * int16(Amplitude) >> 16);
}

// ----------------------------------------------------------------
// Function:	ComputeFinalPeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_FT2::ComputeFinalPeriod() const
{
	const uint16 FinalPeriod = uint16(GetPeriod() + GetPeriodAdd() + GetPeriodAdd2());

	// FT2 zeroes out-of-range period when auto vibrato is active
	const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
	if (pInstrument != nullptr && pInstrument->m_Vibrato.m_Depth > 0 && FinalPeriod >= MAX_PERIOD)
		return 0;

	return FinalPeriod;
}

// ----------------------------------------------------------------
// Function:	ComputeNotePeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_FT2::ComputeNotePeriod(int Note, int FineTune) const
{
	// Emulate same precision as FT2
	const uint FT2FineTune = uint8(FineTune >> 3);
	const uint FT2Tone = (Note << 4) + ((FT2FineTune + 16) & 0xFF);
	F_ASSERT(FT2Tone < 12*10*16 + 16);

	return ComputeTonePeriod(FT2Tone);
}

// ----------------------------------------------------------------
// Function:	ComputeTonePeriod
// Description:	Period of an FT2 note table index
// ----------------------------------------------------------------
int FModuleChannel_FT2::ComputeTonePeriod(int Tone) const
{
	if (HasSongFlag(FLAG_LINEAR_FREQUENCY_TABLE))
		return ((12*10*16 + 16) * 4) - (Tone << 2); // Linear periods
	else
		return FT2_AMIGA_PERIOD_TABLE[Tone]; // Amiga periods
}

// ----------------------------------------------------------------
// Function:	ComputeArpeggioPeriod
// Description:	Snap period to the note table and raise it by the arpeggio note
// ----------------------------------------------------------------
int FModuleChannel_FT2::ComputeArpeggioPeriod(int Period, int Note) const
{
	const int FineTune = (m_LastFineTune >> 3) + 16;

	// FT2 only searches the first 8 octaves
	int LowTone = 0;
	int HighTone = 8*12*16;
	for (int i = 0; i < 8; ++i)
	{
		const int MidTone = ((LowTone + HighTone) >> 1) & ~15;
		if (Period >= ComputeTonePeriod(FMax(MidTone + FineTune - 8, 0)))
			HighTone = MidTone;
		else
			LowTone = MidTone;
	}

	// FT2 clamps to the end of the 8th octave
	int Tone = LowTone + FineTune + (Note << 4);
	if (Tone >= 8*12*16 + 15 - 1)
		Tone = 8*12*16 + 16 - 1;

	return ComputeTonePeriod(Tone);
}

// ----------------------------------------------------------------
// Function:	ResetPeriodAdd
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::ResetPeriodAdd()
{
	// Reset if previous effect was vibrato or arpeggio. FT2 keeps the period of the previous row on tick 0 of an arpeggio that starts on this row
	if ((m_PrevEffect == EFFECT_VIBRATO || m_PrevEffect == EFFECT_VOLSLIDE_VIBRATO) && m_Note.m_Effect != EFFECT_VIBRATO && m_Note.m_Effect != EFFECT_VOLSLIDE_VIBRATO)
		SetPeriodAdd(0);
	else if (m_PrevEffect == EFFECT_ARPEGGIO && m_PrevEffectParam != 0x0)
		SetPeriodAdd(0);
}

// ----------------------------------------------------------------
// Function:	ResetInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::ResetInstrument()
{
	RetrigVolume();
	RetrigEnvelopeVibrato();
}

// ----------------------------------------------------------------
// Function:	RetrigEnvelopeVibrato
// Description:	Retrig effect waveforms, envelopes, fade out and auto vibrato
// ----------------------------------------------------------------
void FModuleChannel_FT2::RetrigEnvelopeVibrato()
{
	// Retrig vibrato wave form
	if (!(m_VibratoControl & 4))
		m_VibratoPosition = 32;

	// Retrig tremolo wave form
	if (!(m_TremoloControl & 4))
		m_TremoloPosition = 32;

	// Effects
	m_bTremorMute = true;
	m_TremorCount = 0;
	m_MultiRetrigTick = 0;

	// FT2 keeps fading out with the speed of the instrument that retriggered, which is 128 for the empty instrument
	const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
	m_FadeOutVolume = 0x8000;
	m_FadeOutSpeed = pInstrument != nullptr ? pInstrument->m_FadeOut : 128;
	m_bKeyOff = false;

	// FT2 only restarts the enabled envelopes and keeps their amplitude and slope
	if (pInstrument != nullptr && pInstrument->HasVolumeEnvelope())
		m_VolumeEnvelope.Retrig();
	if (pInstrument != nullptr && pInstrument->HasPanningEnvelope())
		m_PanningEnvelope.Retrig();

	// FT2 only retriggers the auto vibrato when the instrument has one
	if (pInstrument != nullptr && pInstrument->m_Vibrato.m_Depth > 0)
	{
		const int VibDepth = pInstrument->m_Vibrato.m_Depth;
		const int VibSweep = pInstrument->m_Vibrato.m_Sweep;

		m_InstVibPosition = 0;
		if (VibSweep > 0)
		{
			m_InstVibAmp = 0;
			m_InstVibSweep = uint16((VibDepth << 8) / VibSweep);
		}
		else
		{
			m_InstVibAmp = uint16(VibDepth << 8);
			m_InstVibSweep = 0;
		}
	}

	FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
}

// ----------------------------------------------------------------
// Function:	RetrigVolume
// Description:	Reset volume and panning to the sample
// ----------------------------------------------------------------
void FModuleChannel_FT2::RetrigVolume()
{
	// Volume and Pan
	SetVolumeAdd(0);

	if (GetActiveSample())
	{
		SetVolume(GetActiveSample()->m_Volume);

		if (HasSongFlag(FLAG_NO_PANNING_RESET) == false)
			SetPanning(GetActiveSample()->m_Panning);
	}
}

// ----------------------------------------------------------------
// Function:	SetVolume
// Description:	Set the volume and drop the tremolo volume
// ----------------------------------------------------------------
void FModuleChannel_FT2::SetVolume(int Volume)
{
	SetVolumeAdd(0);
	FModuleChannel::SetVolume(Volume);
	FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
}

// ----------------------------------------------------------------
// Function:	RaisePeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::RaisePeriod(int Delta)
{
	F_ASSERT(Delta >= 0);

	// FT2 clamps as int16, so periods of 32768 and above are not clamped
	const uint16 NewPeriod = uint16(GetPeriod() + Delta);
	SetPeriod(int16(NewPeriod) > MAX_PERIOD - 1 ? MAX_PERIOD - 1 : NewPeriod);
}

// ----------------------------------------------------------------
// Function:	LowerPeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::LowerPeriod(int Delta)
{
	F_ASSERT(Delta >= 0);

	// FT2 clamps as int16, so periods of 32768 and above are clamped to 1
	const uint16 NewPeriod = uint16(GetPeriod() - Delta);
	SetPeriod(int16(NewPeriod) < 1 ? 1 : NewPeriod);
}

// ----------------------------------------------------------------
// Function:	InitEffects
// Description:	Only on tick 0
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitEffects(FModuleState* pState, int NotePeriod)
{
	ResetPeriodAdd();

	const uint8 Effect = m_Note.m_Effect;
	const uint8 EffectParam = m_Note.m_EffectParam;
	const uint8 EffectParamX = EffectParam >> 4;
	const uint8 EffectParamY = EffectParam & 0xF;
	const uint8 VolumeColumn = m_Note.m_VolumeColumn;

	// FT2 also sets the volume for 0x51-0x5F, which SetVolume clamps to 64
	if (VolumeColumn >= 0x10 && VolumeColumn <= 0x5F)
		SetVolume(VolumeColumn - 0x10);
	else if (VolumeColumn)
	{
		const int8 VolumeColumnParam = VolumeColumn & 0xF;

		switch (VolumeColumn >> 4)
		{
			case VOLCOL_FINE_VOLUME_SLIDE_DOWN:
				DoFineVolumeSlide(-VolumeColumnParam);
				break;

			case VOLCOL_FINE_VOLUME_SLIDE_UP:
				DoFineVolumeSlide(VolumeColumnParam);
				break;

			case VOLCOL_SET_VIBRATO_SPEED:
				InitVibrato(VolumeColumnParam, 0);
				break;

			case VOLCOL_SET_PANNING_POSITION:
				SetPanning(VolumeColumnParam << 4);
				break;

			case VOLCOL_TONE_PORTA:
				// FT2 keeps the target and speed on an E90 row
				if (IsTonePortamento())
					InitTonePorta(NotePeriod, VolumeColumnParam << 4);
				break;
		}
	}

	if (Effect != 0 || EffectParam != 0)
	{
		switch (m_Note.m_Effect)
		{
			case EFFECT_TONE_PORTA:
				// FT2 only takes the speed from the volume column when it has a tone portamento too
				InitTonePorta(NotePeriod, VolumeColumn >> 4 == VOLCOL_TONE_PORTA ? 0 : EffectParam);
				break;

			case EFFECT_VOLSLIDE_TONE_PORTA:
				InitTonePorta(NotePeriod, 0);
				break;

			case EFFECT_SET_PANNING:
				SetPanning(EffectParam);
				break;

			case EFFECT_SAMPLE_OFFSET:
				DoSampleOffset(int32(EffectParam) << 8);
				break;

			case EFFECT_PATTERN_JUMP:
				m_pSequencer->SetPatternJump(EffectParam);
				break;

			case EFFECT_SET_VOLUME:
				SetVolume(EffectParam);
				break;

			case EFFECT_PATTERN_BREAK:
			{
				// FT2 goes to row 0 when the break row is above 63
				const int Row = EffectParamX * 10 + EffectParamY;
				m_pSequencer->SetPatternBreak(Row <= 63 ? Row : 0);
				break;
			}

			case EFFECT_E_COMMANDS:
				switch (EffectParamX)
				{
					case EFFECT_E_FINE_PORTA_UP:
						DoFinePortaUp(EffectParamY);
						break;

					case EFFECT_E_FINE_PORTA_DOWN:
						DoFinePortaDown(EffectParamY);
						break;

					case EFFECT_E_SET_GLISSANDO_CTRL:
						m_GlissandoControl = EffectParamY;
						FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
						break;

					case EFFECT_E_SET_VIBRATO_CTRL:
						m_VibratoControl = EffectParamY;
						break;

					case EFFECT_E_PATTERN_REPEAT:
						DoPatternRepeat(pState, EffectParamY);
						break;

					case EFFECT_E_SET_TREMOLO_CTRL:
						m_TremoloControl = EffectParamY;
						break;

					case EFFECT_E_FINE_VOLSLIDE_UP:
						if (EffectParamY)
							m_FineVolumeSlideUpSpeed = EffectParamY;

						DoFineVolumeSlide(m_FineVolumeSlideUpSpeed);
						break;

					case EFFECT_E_FINE_VOLSLIDE_DOWN:
						if (EffectParamY)
							m_FineVolumeSlideDownSpeed = EffectParamY;

						DoFineVolumeSlide(-m_FineVolumeSlideDownSpeed);
						break;

					case EFFECT_E_NOTE_CUT:
						if (EffectParamY == 0)
							SetVolume(0);
						break;

					case EFFECT_E_PATTERN_DELAY:
						m_pSequencer->SetPatternDelay(EffectParamY);
						break;
				}
				break;

			case EFFECT_SET_SPEED:
				// F00 ends the song by setting speed to 0
				if (EffectParam <= 0x1F)
					pState->SetSpeed(EffectParam);
				else
					pState->SetTempo(EffectParam);
				break;

			case EFFECT_SET_GLOBAL_VOLUME:
				m_pSequencer->SetGlobalVolume(EffectParam);
				break;

			case EFFECT_SET_ENVELOPE_POSITION:
			{
				const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
				if (pInstrument != nullptr)
				{
					if (pInstrument->HasVolumeEnvelope())
						m_VolumeEnvelope.SetPosition(pInstrument->m_VolumeEnvelope, EffectParam);

					// FT2 bug: the panning envelope position is set when the volume envelope has a sustain point
					if (pInstrument->m_VolumeEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_SUSTAIN)
						m_PanningEnvelope.SetPosition(pInstrument->m_PanningEnvelope, EffectParam);
				}
				break;
			}

			case EFFECT_MULTI_RETRIG:
				InitMultiRetrig(EffectParamX, EffectParamY);
				break;

			case EFFECT_EXTRA_FINE_PORTA:
				switch (EffectParamX)
				{
					case EFFECT_EXTRA_FINE_PORTA_UP:
						DoExtraFinePortaUp(EffectParamY);
						break;

					case EFFECT_EXTRA_FINE_PORTA_DOWN:
						DoExtraFinePortaDown(EffectParamY);
						break;
				}
				break;
		}
	}

	// Instrument
	ProcessInstrument(pState);
}

// ----------------------------------------------------------------
// Function:	InitNoteDelay
// Description:	Tick 0 of a delayed note
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitNoteDelay(const FModuleState* pState)
{
	ResetPeriodAdd();

	// FT2 skips all tick 0 effects
	ProcessInstrument(pState);
}

// ----------------------------------------------------------------
// Function:	InitVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitVolumeSlide(int8 UpSpeed, int8 DownSpeed)
{
	if (UpSpeed)
		m_VolumeSlideSpeed = UpSpeed;
	else if (DownSpeed)
		m_VolumeSlideSpeed = -DownSpeed;
}

// ----------------------------------------------------------------
// Function:	UpdateVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateVolumeSlide()
{
	SetVolume(GetVolume() + m_VolumeSlideSpeed);
}

// ----------------------------------------------------------------
// Function:	InitGlobalVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitGlobalVolumeSlide(int8 UpSpeed, int8 DownSpeed)
{
	if (UpSpeed)
		m_GlobalVolumeSlideSpeed = UpSpeed;
	else if (DownSpeed)
		m_GlobalVolumeSlideSpeed = -DownSpeed;
}

// ----------------------------------------------------------------
// Function:	UpdateGlobalVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateGlobalVolumeSlide(FModuleState* pState)
{
	m_pSequencer->SetGlobalVolume(pState->GetGlobalVolume() + m_GlobalVolumeSlideSpeed);
}

// ----------------------------------------------------------------
// Function:	InitPanSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitPanSlide(int8 RightSpeed, int8 LeftSpeed)
{
	if (RightSpeed)
		m_PanSlideSpeed = RightSpeed;
	else if (LeftSpeed)
		m_PanSlideSpeed = -LeftSpeed;
}

// ----------------------------------------------------------------
// Function:	UpdatePanSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdatePanSlide()
{
	SetPanning(GetPanning() + m_PanSlideSpeed);
}

// ----------------------------------------------------------------
// Function:	InitPortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitPortaUp(uint8 Speed)
{
	if (Speed)
		m_PortaUpSpeed = int16(Speed) << 2;
}

// ----------------------------------------------------------------
// Function:	UpdatePortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdatePortaUp()
{
	LowerPeriod(m_PortaUpSpeed);
	SetPeriodAdd(0); // Disables volume column vibrato
}

// ----------------------------------------------------------------
// Function:	InitPortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitPortaDown(uint8 Speed)
{
	if (Speed)
		m_PortaDownSpeed = int16(Speed) << 2;
}

// ----------------------------------------------------------------
// Function:	UpdatePortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdatePortaDown()
{
	RaisePeriod(m_PortaDownSpeed);
	SetPeriodAdd(0); // Disables volume column vibrato
}

// ----------------------------------------------------------------
// Function:	InitTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitTonePorta(int NotePeriod, int Speed)
{
	// FT2 keeps the target and direction when the row has no note
	if (NotePeriod)
	{
		m_TonePortaPeriodTarget = int16(NotePeriod);

		if (NotePeriod == GetPeriod())
			m_TonePortaDirection = 0;
		else if (NotePeriod > GetPeriod())
			m_TonePortaDirection = 1;
		else
			m_TonePortaDirection = -1;
	}

	if (Speed)
		m_TonePortaSpeed = int16(Speed) << 2;
}

// ----------------------------------------------------------------
// Function:	UpdateTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateTonePorta()
{
	if (m_TonePortaDirection == 0)
		return;

	// FT2 slides from the current period and raises it from then on once the target is reached
	if (m_TonePortaDirection < 0)
	{
		const uint16 NewPeriod = uint16(GetPeriod() - m_TonePortaSpeed);
		if (int16(NewPeriod) <= m_TonePortaPeriodTarget)
		{
			m_TonePortaDirection = 1;
			SetPeriod(m_TonePortaPeriodTarget);
		}
		else
		{
			SetPeriod(NewPeriod);
		}
	}
	else
	{
		const uint16 NewPeriod = uint16(GetPeriod() + m_TonePortaSpeed);
		SetPeriod(NewPeriod >= m_TonePortaPeriodTarget ? m_TonePortaPeriodTarget : NewPeriod);
	}

	// FT2 replaces the output period on every slide tick and glissando snaps it to a note. It stays until another effect replaces it
	SetPeriodAdd(m_GlissandoControl ? ComputeArpeggioPeriod(GetPeriod(), 0) - GetPeriod() : 0);
}

// ----------------------------------------------------------------
// Function:	DoFinePortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoFinePortaUp(uint8 Speed)
{
	if (Speed)
		m_FinePortaUpSpeed = uint8(Speed << 2);

	LowerPeriod(m_FinePortaUpSpeed);
	SetPeriodAdd(0); // FT2 also replaces the output period
}

// ----------------------------------------------------------------
// Function:	DoFinePortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoFinePortaDown(uint8 Speed)
{
	if (Speed)
		m_FinePortaDownSpeed = uint8(Speed << 2);

	RaisePeriod(m_FinePortaDownSpeed);
	SetPeriodAdd(0); // FT2 also replaces the output period
}

// ----------------------------------------------------------------
// Function:	DoExtraFinePortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoExtraFinePortaUp(uint8 Speed)
{
	if (Speed)
		m_ExtraFinePortaUpSpeed = Speed;

	LowerPeriod(m_ExtraFinePortaUpSpeed);
	SetPeriodAdd(0); // FT2 also replaces the output period
}

// ----------------------------------------------------------------
// Function:	DoExtraFinePortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoExtraFinePortaDown(uint8 Speed)
{
	if (Speed)
		m_ExtraFinePortaDownSpeed = Speed;

	RaisePeriod(m_ExtraFinePortaDownSpeed);
	SetPeriodAdd(0); // FT2 also replaces the output period
}

// ----------------------------------------------------------------
// Function:	DoNoteCut
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoNoteCut(int Delay, int CurrentTick)
{
	if (CurrentTick == Delay)
		SetVolume(0);
}

// ----------------------------------------------------------------
// Function:	KeyOff
// Description:	Release the sustain and cut the volume when there is no volume envelope
// ----------------------------------------------------------------
void FModuleChannel_FT2::KeyOff()
{
	const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
	if (pInstrument != nullptr)
	{
		// FT2 bug: the panning envelope counter is stopped when the panning envelope is off
		if (!pInstrument->HasPanningEnvelope())
			m_PanningEnvelope.KeyOff(pInstrument->m_PanningEnvelope);

		if (pInstrument->HasVolumeEnvelope())
			m_VolumeEnvelope.KeyOff(pInstrument->m_VolumeEnvelope);
		else
			SetVolume(0);
	}

	m_bKeyOff = true;
}

// ----------------------------------------------------------------
// Function:	DoNoteDelay
// Description:	Trigger the delayed note on the delay tick
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoNoteDelay(FModuleState* pState, int Delay)
{
	if (pState->GetTick() != Delay)
		return;

	// FT2 triggers the note without effects or tone portamento and uses the last note when there is none
	if (IsKeyOffNote())
	{
		KeyOff();
	}
	else if (m_Note.m_NoteNumber != -1 || m_LastNoteNumber != -1)
	{
		HandleNewNote(m_Note.m_NoteNumber != -1 ? m_Note.m_NoteNumber : m_LastNoteNumber, false);
	}

	if (m_Note.m_iInstrument != -1)
		RetrigVolume();

	// FT2 retriggers envelopes even after key off
	RetrigEnvelopeVibrato();

	// Only volume and panning are set from the volume column
	const uint8 VolumeColumn = m_Note.m_VolumeColumn;
	if (VolumeColumn >= 0x10 && VolumeColumn <= 0x50)
	{
		SetVolume(VolumeColumn - 0x10);
	}
	else if (VolumeColumn >> 4 == VOLCOL_SET_PANNING_POSITION)
	{
		// FT2 ignores key-off panning without an instrument number or panning envelope until the next note or panning slide
		const FModuleInstrument_FT2* pInstrument = GetActiveInstrument();
		if (!IsKeyOffNote() || m_Note.m_iInstrument != -1 || (pInstrument != nullptr && pInstrument->HasPanningEnvelope()))
			SetPanning((VolumeColumn & 0xF) << 4);
	}
}

// ----------------------------------------------------------------
// Function:	DoFineVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoFineVolumeSlide(int8 Speed)
{
	SetVolume(GetVolume() + Speed);
}

// ----------------------------------------------------------------
// Function:	DoArpeggio
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoArpeggio(FModuleState* pState)
{
	if (!GetActiveSample())
		return;

	const int Note0 = m_Note.GetEffectParamX();
	const int Note1 = m_Note.GetEffectParamY();

	int Tick = pState->GetSpeed() - pState->GetTick();

	// LUT overflow emulation
	if (Tick == 16)
		Tick = 0;
	else if (Tick > 16)
		Tick = 2;
	else
		Tick %= 3;

	switch (Tick)
	{
		case 0:
			SetPeriodAdd(0);
			break;
		case 1:
			SetPeriodAdd(ComputeArpeggioPeriod(GetPeriod(), Note0) - GetPeriod());
			break;
		case 2:
			SetPeriodAdd(ComputeArpeggioPeriod(GetPeriod(), Note1) - GetPeriod());
			break;
	}
}

// ----------------------------------------------------------------
// Function:	InitVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitVibrato(uint8 Speed, uint8 Depth)
{
	if (Speed)
		m_VibratoSpeed = Speed;

	if (Depth)
		m_VibratoDepth = Depth;
}

// ----------------------------------------------------------------
// Function:	UpdateVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateVibrato()
{
	// FT2 scales the magnitude of the wave and applies the sign afterwards
	const bool bNegative = m_VibratoPosition < 32;
	int Vibrato;
	switch (m_VibratoControl & 3)
	{
		case 0: // Sine
			Vibrato = FModuleUtil::MOD_VIBRATO_SINE_TABLE[m_VibratoPosition & 31];
			break;

		case 1: // Ramp down
			Vibrato = (m_VibratoPosition & 31) << 3;
			if (bNegative)
				Vibrato = 255 - Vibrato;
			break;

		default: // Square
			Vibrato = 255;
			break;
	}

	Vibrato = Vibrato * m_VibratoDepth >> 5;
	SetPeriodAdd(bNegative ? -Vibrato : Vibrato);

	m_VibratoPosition = (m_VibratoPosition + m_VibratoSpeed) & 63;
}

// ----------------------------------------------------------------
// Function:	InitTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitTremolo(uint8 Speed, uint8 Depth)
{
	if (Speed)
		m_TremoloSpeed = Speed;

	if (Depth)
		m_TremoloDepth = Depth;
}

// ----------------------------------------------------------------
// Function:	UpdateTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateTremolo()
{
	// FT2 scales the magnitude of the wave and applies the sign afterwards
	int Tremolo;
	switch (m_TremoloControl & 3)
	{
		case 0: // Sine
			Tremolo = FModuleUtil::MOD_VIBRATO_SINE_TABLE[m_TremoloPosition & 31];
			break;

		case 1: // Ramp down
			// FT2 flips the ramp from the vibrato position instead of the tremolo position
			Tremolo = (m_TremoloPosition & 31) << 3;
			if (m_VibratoPosition < 32)
				Tremolo = 255 - Tremolo;
			break;

		default: // Square
			Tremolo = 255;
			break;
	}

	Tremolo = Tremolo * m_TremoloDepth >> 6;
	SetVolumeAdd(m_TremoloPosition < 32 ? -Tremolo : Tremolo);

	m_TremoloPosition = (m_TremoloPosition + m_TremoloSpeed) & 63;
}

// ----------------------------------------------------------------
// Function:	DoSampleOffset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoSampleOffset(int SampleOffset)
{
	// FT2 only updates the offset memory when a note starts, so not on a key-off note or a tone portamento row
	if (!GetActiveSample() || m_Note.m_NoteNumber == -1 || IsKeyOffNote() || IsTonePortamento())
		return;

	if (SampleOffset)
		m_SampleOffset = SampleOffset;

	// Stop if >= Loop End
	if (GetActiveSample()->m_LoopMode != FModuleWaveform::LLoopMode::NONE)
	{
		if (m_SampleOffset >= GetActiveSample()->m_LoopEnd)
		{
			StopVoice();
			return;
		}
	}

	// Stop if >= Data Length
	if (m_SampleOffset >= GetActiveSample()->m_nSamples)
	{
		StopVoice();
		return;
	}

	SetTrigPosition(m_SampleOffset);
}

// ----------------------------------------------------------------
// Function:	InitMultiRetrig
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitMultiRetrig(uint8 Vol, uint8 Rate)
{
	if (Vol)
		m_MultiRetrigVol = Vol;

	if (Rate)
		m_MultiRetrigRate = Rate;

	// FT2 only counts tick 0 when the tick 0 volume column effect leaves the volume column byte at zero
	const uint8 VolumeColumn = m_Note.m_VolumeColumn;
	bool bCountTick = false;
	switch (VolumeColumn >> 4)
	{
		// Empty or set volume
		case 0x0:
		case 0x1:
		case VOLCOL_SET_VIBRATO_SPEED:
		case VOLCOL_SET_PANNING_POSITION:
			bCountTick = (VolumeColumn & 0xF) == 0;
			break;

		// Volume column byte becomes the new volume
		case VOLCOL_FINE_VOLUME_SLIDE_DOWN:
		case VOLCOL_FINE_VOLUME_SLIDE_UP:
			bCountTick = GetVolume() == 0;
			break;
	}

	if (bCountTick)
		UpdateMultiRetrig();
}

// ----------------------------------------------------------------
// Function:	UpdateMultiRetrig
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateMultiRetrig()
{
	if (++m_MultiRetrigTick >= m_MultiRetrigRate)
	{
		m_MultiRetrigTick = 0;

		RetrigNote();

		int NewVolume = GetVolume();

		switch (m_MultiRetrigVol)
		{
			case 1:
				NewVolume--;
				break;
			case 2:
				NewVolume -= 2;
				break;
			case 3:
				NewVolume -= 4;
				break;
			case 4:
				NewVolume -= 8;
				break;
			case 5:
				NewVolume -= 16;
				break;
			case 6:
				NewVolume = (NewVolume >> 1) + (NewVolume >> 3) + (NewVolume >> 4);
				break;
			case 7:
				NewVolume >>= 1;
				break;
			case 9:
				NewVolume++;
				break;
			case 0xA:
				NewVolume += 2;
				break;
			case 0xB:
				NewVolume += 4;
				break;
			case 0xC:
				NewVolume += 8;
				break;
			case 0xD:
				NewVolume += 16;
				break;
			case 0xE:
				NewVolume = NewVolume * 3 / 2;
				break;
			case 0xF:
				NewVolume <<= 1;
				break;
		};

		SetVolume(NewVolume);

		// FT2 applies the set volume or set panning of the volume column again
		const uint8 VolumeColumn = m_Note.m_VolumeColumn;
		if (VolumeColumn >= 0x10 && VolumeColumn <= 0x50)
			SetVolume(VolumeColumn - 0x10);
		else if (VolumeColumn >> 4 == VOLCOL_SET_PANNING_POSITION)
			SetPanning((VolumeColumn & 0xF) << 4);
	}
}

// ----------------------------------------------------------------
// Function:	InitTremor
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::InitTremor(uint8 OnTime, uint8 OffTime)
{
	if (OnTime || OffTime)
	{
		m_TremorOn = OnTime;
		m_TremorOff = OffTime;
	}
}

// ----------------------------------------------------------------
// Function:	UpdateTremor
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::UpdateTremor()
{
	// FT2 counts each phase down from the time read when the phase starts
	if (m_TremorCount == 0)
	{
		m_bTremorMute = !m_bTremorMute;
		m_TremorCount = m_bTremorMute ? m_TremorOff : m_TremorOn;
	}
	else
	{
		m_TremorCount--;
	}

	SetVolumeAdd(0);
	SetMuted(m_bTremorMute);
}

// ----------------------------------------------------------------
// Function:	DoPatternRepeat
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_FT2::DoPatternRepeat(FModuleState* pState, int Count)
{
	if (Count == 0)
	{
		// Set start position
		m_PatternRepeatStart = pState->GetRow();
	}
	else
	{
		// Set repeat count
		if (m_PatternRepeatCount == -1)
			m_PatternRepeatCount = Count;

		// Jump back
		if (m_PatternRepeatCount > 0)
			m_pSequencer->SetPatternRepeatPos(m_PatternRepeatStart);

		--m_PatternRepeatCount;
	}
}

// ----------------------------------------------------------------
// Function:	IsTonePortamento
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_FT2::IsTonePortamento() const
{
	const int c = m_Note.m_Effect;
	const int v = m_Note.m_VolumeColumn;

	// FT2 plays the note on an E90 row and only runs the volume column tone portamento on the later ticks
	const bool bRetrig = c == EFFECT_E_COMMANDS && m_Note.m_EffectParam == 0x90;
	return c == EFFECT_TONE_PORTA || c == EFFECT_VOLSLIDE_TONE_PORTA || ((v >> 4) == VOLCOL_TONE_PORTA && !bRetrig);
}
