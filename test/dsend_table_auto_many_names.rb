# A send by a name the run gives, in a program with more names such a send may
# reach than the switch is kept for (4300): the sends go through the run-time
# method table. Each class has 110 methods of its own.
class DtaNode; def t = "ab"; end
class DtaBase
  attr_reader :c
  attr_accessor :tag
  def initialize; @c = 0; @tag = nil; end
  def on_any(node, k = 2) = @c += node.t.size * k
  def with_blk(n) = yield(n) + @c
  def kw(a, b: 3) = a + b
  def rest(*a) = a.size
  private def hidden(node) = 99
end
class DtaC0 < DtaBase
  def on_s(node) = @c += node.t.size + 0
  def on_any(node, k = 3) = super + 1
  def u0_0(node) = @c += 0; def u0_1(node) = @c += 1; def u0_2(node) = @c += 2; def u0_3(node) = @c += 3; def u0_4(node) = @c += 4; def u0_5(node) = @c += 5; def u0_6(node) = @c += 6; def u0_7(node) = @c += 7
  def u0_8(node) = @c += 8; def u0_9(node) = @c += 9; def u0_10(node) = @c += 10; def u0_11(node) = @c += 11; def u0_12(node) = @c += 12; def u0_13(node) = @c += 13; def u0_14(node) = @c += 14; def u0_15(node) = @c += 15
  def u0_16(node) = @c += 16; def u0_17(node) = @c += 17; def u0_18(node) = @c += 18; def u0_19(node) = @c += 19; def u0_20(node) = @c += 20; def u0_21(node) = @c += 21; def u0_22(node) = @c += 22; def u0_23(node) = @c += 23
  def u0_24(node) = @c += 24; def u0_25(node) = @c += 25; def u0_26(node) = @c += 26; def u0_27(node) = @c += 27; def u0_28(node) = @c += 28; def u0_29(node) = @c += 29; def u0_30(node) = @c += 30; def u0_31(node) = @c += 31
  def u0_32(node) = @c += 32; def u0_33(node) = @c += 33; def u0_34(node) = @c += 34; def u0_35(node) = @c += 35; def u0_36(node) = @c += 36; def u0_37(node) = @c += 37; def u0_38(node) = @c += 38; def u0_39(node) = @c += 39
  def u0_40(node) = @c += 40; def u0_41(node) = @c += 41; def u0_42(node) = @c += 42; def u0_43(node) = @c += 43; def u0_44(node) = @c += 44; def u0_45(node) = @c += 45; def u0_46(node) = @c += 46; def u0_47(node) = @c += 47
  def u0_48(node) = @c += 48; def u0_49(node) = @c += 49; def u0_50(node) = @c += 50; def u0_51(node) = @c += 51; def u0_52(node) = @c += 52; def u0_53(node) = @c += 53; def u0_54(node) = @c += 54; def u0_55(node) = @c += 55
  def u0_56(node) = @c += 56; def u0_57(node) = @c += 57; def u0_58(node) = @c += 58; def u0_59(node) = @c += 59; def u0_60(node) = @c += 60; def u0_61(node) = @c += 61; def u0_62(node) = @c += 62; def u0_63(node) = @c += 63
  def u0_64(node) = @c += 64; def u0_65(node) = @c += 65; def u0_66(node) = @c += 66; def u0_67(node) = @c += 67; def u0_68(node) = @c += 68; def u0_69(node) = @c += 69; def u0_70(node) = @c += 70; def u0_71(node) = @c += 71
  def u0_72(node) = @c += 72; def u0_73(node) = @c += 73; def u0_74(node) = @c += 74; def u0_75(node) = @c += 75; def u0_76(node) = @c += 76; def u0_77(node) = @c += 77; def u0_78(node) = @c += 78; def u0_79(node) = @c += 79
  def u0_80(node) = @c += 80; def u0_81(node) = @c += 81; def u0_82(node) = @c += 82; def u0_83(node) = @c += 83; def u0_84(node) = @c += 84; def u0_85(node) = @c += 85; def u0_86(node) = @c += 86; def u0_87(node) = @c += 87
  def u0_88(node) = @c += 88; def u0_89(node) = @c += 89; def u0_90(node) = @c += 90; def u0_91(node) = @c += 91; def u0_92(node) = @c += 92; def u0_93(node) = @c += 93; def u0_94(node) = @c += 94; def u0_95(node) = @c += 95
  def u0_96(node) = @c += 96; def u0_97(node) = @c += 97; def u0_98(node) = @c += 98; def u0_99(node) = @c += 99; def u0_100(node) = @c += 100; def u0_101(node) = @c += 101; def u0_102(node) = @c += 102; def u0_103(node) = @c += 103
  def u0_104(node) = @c += 104; def u0_105(node) = @c += 105; def u0_106(node) = @c += 106; def u0_107(node) = @c += 107; def u0_108(node) = @c += 108; def u0_109(node) = @c += 109
end
class DtaC1 < DtaBase
  def on_s(node) = @c += node.t.size + 1
  def u1_0(node) = @c += 0; def u1_1(node) = @c += 1; def u1_2(node) = @c += 2; def u1_3(node) = @c += 3; def u1_4(node) = @c += 4; def u1_5(node) = @c += 5; def u1_6(node) = @c += 6; def u1_7(node) = @c += 7
  def u1_8(node) = @c += 8; def u1_9(node) = @c += 9; def u1_10(node) = @c += 10; def u1_11(node) = @c += 11; def u1_12(node) = @c += 12; def u1_13(node) = @c += 13; def u1_14(node) = @c += 14; def u1_15(node) = @c += 15
  def u1_16(node) = @c += 16; def u1_17(node) = @c += 17; def u1_18(node) = @c += 18; def u1_19(node) = @c += 19; def u1_20(node) = @c += 20; def u1_21(node) = @c += 21; def u1_22(node) = @c += 22; def u1_23(node) = @c += 23
  def u1_24(node) = @c += 24; def u1_25(node) = @c += 25; def u1_26(node) = @c += 26; def u1_27(node) = @c += 27; def u1_28(node) = @c += 28; def u1_29(node) = @c += 29; def u1_30(node) = @c += 30; def u1_31(node) = @c += 31
  def u1_32(node) = @c += 32; def u1_33(node) = @c += 33; def u1_34(node) = @c += 34; def u1_35(node) = @c += 35; def u1_36(node) = @c += 36; def u1_37(node) = @c += 37; def u1_38(node) = @c += 38; def u1_39(node) = @c += 39
  def u1_40(node) = @c += 40; def u1_41(node) = @c += 41; def u1_42(node) = @c += 42; def u1_43(node) = @c += 43; def u1_44(node) = @c += 44; def u1_45(node) = @c += 45; def u1_46(node) = @c += 46; def u1_47(node) = @c += 47
  def u1_48(node) = @c += 48; def u1_49(node) = @c += 49; def u1_50(node) = @c += 50; def u1_51(node) = @c += 51; def u1_52(node) = @c += 52; def u1_53(node) = @c += 53; def u1_54(node) = @c += 54; def u1_55(node) = @c += 55
  def u1_56(node) = @c += 56; def u1_57(node) = @c += 57; def u1_58(node) = @c += 58; def u1_59(node) = @c += 59; def u1_60(node) = @c += 60; def u1_61(node) = @c += 61; def u1_62(node) = @c += 62; def u1_63(node) = @c += 63
  def u1_64(node) = @c += 64; def u1_65(node) = @c += 65; def u1_66(node) = @c += 66; def u1_67(node) = @c += 67; def u1_68(node) = @c += 68; def u1_69(node) = @c += 69; def u1_70(node) = @c += 70; def u1_71(node) = @c += 71
  def u1_72(node) = @c += 72; def u1_73(node) = @c += 73; def u1_74(node) = @c += 74; def u1_75(node) = @c += 75; def u1_76(node) = @c += 76; def u1_77(node) = @c += 77; def u1_78(node) = @c += 78; def u1_79(node) = @c += 79
  def u1_80(node) = @c += 80; def u1_81(node) = @c += 81; def u1_82(node) = @c += 82; def u1_83(node) = @c += 83; def u1_84(node) = @c += 84; def u1_85(node) = @c += 85; def u1_86(node) = @c += 86; def u1_87(node) = @c += 87
  def u1_88(node) = @c += 88; def u1_89(node) = @c += 89; def u1_90(node) = @c += 90; def u1_91(node) = @c += 91; def u1_92(node) = @c += 92; def u1_93(node) = @c += 93; def u1_94(node) = @c += 94; def u1_95(node) = @c += 95
  def u1_96(node) = @c += 96; def u1_97(node) = @c += 97; def u1_98(node) = @c += 98; def u1_99(node) = @c += 99; def u1_100(node) = @c += 100; def u1_101(node) = @c += 101; def u1_102(node) = @c += 102; def u1_103(node) = @c += 103
  def u1_104(node) = @c += 104; def u1_105(node) = @c += 105; def u1_106(node) = @c += 106; def u1_107(node) = @c += 107; def u1_108(node) = @c += 108; def u1_109(node) = @c += 109
end
class DtaC2 < DtaBase
  def on_s(node) = @c += node.t.size + 2
  def u2_0(node) = @c += 0; def u2_1(node) = @c += 1; def u2_2(node) = @c += 2; def u2_3(node) = @c += 3; def u2_4(node) = @c += 4; def u2_5(node) = @c += 5; def u2_6(node) = @c += 6; def u2_7(node) = @c += 7
  def u2_8(node) = @c += 8; def u2_9(node) = @c += 9; def u2_10(node) = @c += 10; def u2_11(node) = @c += 11; def u2_12(node) = @c += 12; def u2_13(node) = @c += 13; def u2_14(node) = @c += 14; def u2_15(node) = @c += 15
  def u2_16(node) = @c += 16; def u2_17(node) = @c += 17; def u2_18(node) = @c += 18; def u2_19(node) = @c += 19; def u2_20(node) = @c += 20; def u2_21(node) = @c += 21; def u2_22(node) = @c += 22; def u2_23(node) = @c += 23
  def u2_24(node) = @c += 24; def u2_25(node) = @c += 25; def u2_26(node) = @c += 26; def u2_27(node) = @c += 27; def u2_28(node) = @c += 28; def u2_29(node) = @c += 29; def u2_30(node) = @c += 30; def u2_31(node) = @c += 31
  def u2_32(node) = @c += 32; def u2_33(node) = @c += 33; def u2_34(node) = @c += 34; def u2_35(node) = @c += 35; def u2_36(node) = @c += 36; def u2_37(node) = @c += 37; def u2_38(node) = @c += 38; def u2_39(node) = @c += 39
  def u2_40(node) = @c += 40; def u2_41(node) = @c += 41; def u2_42(node) = @c += 42; def u2_43(node) = @c += 43; def u2_44(node) = @c += 44; def u2_45(node) = @c += 45; def u2_46(node) = @c += 46; def u2_47(node) = @c += 47
  def u2_48(node) = @c += 48; def u2_49(node) = @c += 49; def u2_50(node) = @c += 50; def u2_51(node) = @c += 51; def u2_52(node) = @c += 52; def u2_53(node) = @c += 53; def u2_54(node) = @c += 54; def u2_55(node) = @c += 55
  def u2_56(node) = @c += 56; def u2_57(node) = @c += 57; def u2_58(node) = @c += 58; def u2_59(node) = @c += 59; def u2_60(node) = @c += 60; def u2_61(node) = @c += 61; def u2_62(node) = @c += 62; def u2_63(node) = @c += 63
  def u2_64(node) = @c += 64; def u2_65(node) = @c += 65; def u2_66(node) = @c += 66; def u2_67(node) = @c += 67; def u2_68(node) = @c += 68; def u2_69(node) = @c += 69; def u2_70(node) = @c += 70; def u2_71(node) = @c += 71
  def u2_72(node) = @c += 72; def u2_73(node) = @c += 73; def u2_74(node) = @c += 74; def u2_75(node) = @c += 75; def u2_76(node) = @c += 76; def u2_77(node) = @c += 77; def u2_78(node) = @c += 78; def u2_79(node) = @c += 79
  def u2_80(node) = @c += 80; def u2_81(node) = @c += 81; def u2_82(node) = @c += 82; def u2_83(node) = @c += 83; def u2_84(node) = @c += 84; def u2_85(node) = @c += 85; def u2_86(node) = @c += 86; def u2_87(node) = @c += 87
  def u2_88(node) = @c += 88; def u2_89(node) = @c += 89; def u2_90(node) = @c += 90; def u2_91(node) = @c += 91; def u2_92(node) = @c += 92; def u2_93(node) = @c += 93; def u2_94(node) = @c += 94; def u2_95(node) = @c += 95
  def u2_96(node) = @c += 96; def u2_97(node) = @c += 97; def u2_98(node) = @c += 98; def u2_99(node) = @c += 99; def u2_100(node) = @c += 100; def u2_101(node) = @c += 101; def u2_102(node) = @c += 102; def u2_103(node) = @c += 103
  def u2_104(node) = @c += 104; def u2_105(node) = @c += 105; def u2_106(node) = @c += 106; def u2_107(node) = @c += 107; def u2_108(node) = @c += 108; def u2_109(node) = @c += 109
end
class DtaC3 < DtaBase
  def on_s(node) = @c += node.t.size + 3
  def u3_0(node) = @c += 0; def u3_1(node) = @c += 1; def u3_2(node) = @c += 2; def u3_3(node) = @c += 3; def u3_4(node) = @c += 4; def u3_5(node) = @c += 5; def u3_6(node) = @c += 6; def u3_7(node) = @c += 7
  def u3_8(node) = @c += 8; def u3_9(node) = @c += 9; def u3_10(node) = @c += 10; def u3_11(node) = @c += 11; def u3_12(node) = @c += 12; def u3_13(node) = @c += 13; def u3_14(node) = @c += 14; def u3_15(node) = @c += 15
  def u3_16(node) = @c += 16; def u3_17(node) = @c += 17; def u3_18(node) = @c += 18; def u3_19(node) = @c += 19; def u3_20(node) = @c += 20; def u3_21(node) = @c += 21; def u3_22(node) = @c += 22; def u3_23(node) = @c += 23
  def u3_24(node) = @c += 24; def u3_25(node) = @c += 25; def u3_26(node) = @c += 26; def u3_27(node) = @c += 27; def u3_28(node) = @c += 28; def u3_29(node) = @c += 29; def u3_30(node) = @c += 30; def u3_31(node) = @c += 31
  def u3_32(node) = @c += 32; def u3_33(node) = @c += 33; def u3_34(node) = @c += 34; def u3_35(node) = @c += 35; def u3_36(node) = @c += 36; def u3_37(node) = @c += 37; def u3_38(node) = @c += 38; def u3_39(node) = @c += 39
  def u3_40(node) = @c += 40; def u3_41(node) = @c += 41; def u3_42(node) = @c += 42; def u3_43(node) = @c += 43; def u3_44(node) = @c += 44; def u3_45(node) = @c += 45; def u3_46(node) = @c += 46; def u3_47(node) = @c += 47
  def u3_48(node) = @c += 48; def u3_49(node) = @c += 49; def u3_50(node) = @c += 50; def u3_51(node) = @c += 51; def u3_52(node) = @c += 52; def u3_53(node) = @c += 53; def u3_54(node) = @c += 54; def u3_55(node) = @c += 55
  def u3_56(node) = @c += 56; def u3_57(node) = @c += 57; def u3_58(node) = @c += 58; def u3_59(node) = @c += 59; def u3_60(node) = @c += 60; def u3_61(node) = @c += 61; def u3_62(node) = @c += 62; def u3_63(node) = @c += 63
  def u3_64(node) = @c += 64; def u3_65(node) = @c += 65; def u3_66(node) = @c += 66; def u3_67(node) = @c += 67; def u3_68(node) = @c += 68; def u3_69(node) = @c += 69; def u3_70(node) = @c += 70; def u3_71(node) = @c += 71
  def u3_72(node) = @c += 72; def u3_73(node) = @c += 73; def u3_74(node) = @c += 74; def u3_75(node) = @c += 75; def u3_76(node) = @c += 76; def u3_77(node) = @c += 77; def u3_78(node) = @c += 78; def u3_79(node) = @c += 79
  def u3_80(node) = @c += 80; def u3_81(node) = @c += 81; def u3_82(node) = @c += 82; def u3_83(node) = @c += 83; def u3_84(node) = @c += 84; def u3_85(node) = @c += 85; def u3_86(node) = @c += 86; def u3_87(node) = @c += 87
  def u3_88(node) = @c += 88; def u3_89(node) = @c += 89; def u3_90(node) = @c += 90; def u3_91(node) = @c += 91; def u3_92(node) = @c += 92; def u3_93(node) = @c += 93; def u3_94(node) = @c += 94; def u3_95(node) = @c += 95
  def u3_96(node) = @c += 96; def u3_97(node) = @c += 97; def u3_98(node) = @c += 98; def u3_99(node) = @c += 99; def u3_100(node) = @c += 100; def u3_101(node) = @c += 101; def u3_102(node) = @c += 102; def u3_103(node) = @c += 103
  def u3_104(node) = @c += 104; def u3_105(node) = @c += 105; def u3_106(node) = @c += 106; def u3_107(node) = @c += 107; def u3_108(node) = @c += 108; def u3_109(node) = @c += 109
end
class DtaC4 < DtaBase
  def on_s(node) = @c += node.t.size + 4
  def u4_0(node) = @c += 0; def u4_1(node) = @c += 1; def u4_2(node) = @c += 2; def u4_3(node) = @c += 3; def u4_4(node) = @c += 4; def u4_5(node) = @c += 5; def u4_6(node) = @c += 6; def u4_7(node) = @c += 7
  def u4_8(node) = @c += 8; def u4_9(node) = @c += 9; def u4_10(node) = @c += 10; def u4_11(node) = @c += 11; def u4_12(node) = @c += 12; def u4_13(node) = @c += 13; def u4_14(node) = @c += 14; def u4_15(node) = @c += 15
  def u4_16(node) = @c += 16; def u4_17(node) = @c += 17; def u4_18(node) = @c += 18; def u4_19(node) = @c += 19; def u4_20(node) = @c += 20; def u4_21(node) = @c += 21; def u4_22(node) = @c += 22; def u4_23(node) = @c += 23
  def u4_24(node) = @c += 24; def u4_25(node) = @c += 25; def u4_26(node) = @c += 26; def u4_27(node) = @c += 27; def u4_28(node) = @c += 28; def u4_29(node) = @c += 29; def u4_30(node) = @c += 30; def u4_31(node) = @c += 31
  def u4_32(node) = @c += 32; def u4_33(node) = @c += 33; def u4_34(node) = @c += 34; def u4_35(node) = @c += 35; def u4_36(node) = @c += 36; def u4_37(node) = @c += 37; def u4_38(node) = @c += 38; def u4_39(node) = @c += 39
  def u4_40(node) = @c += 40; def u4_41(node) = @c += 41; def u4_42(node) = @c += 42; def u4_43(node) = @c += 43; def u4_44(node) = @c += 44; def u4_45(node) = @c += 45; def u4_46(node) = @c += 46; def u4_47(node) = @c += 47
  def u4_48(node) = @c += 48; def u4_49(node) = @c += 49; def u4_50(node) = @c += 50; def u4_51(node) = @c += 51; def u4_52(node) = @c += 52; def u4_53(node) = @c += 53; def u4_54(node) = @c += 54; def u4_55(node) = @c += 55
  def u4_56(node) = @c += 56; def u4_57(node) = @c += 57; def u4_58(node) = @c += 58; def u4_59(node) = @c += 59; def u4_60(node) = @c += 60; def u4_61(node) = @c += 61; def u4_62(node) = @c += 62; def u4_63(node) = @c += 63
  def u4_64(node) = @c += 64; def u4_65(node) = @c += 65; def u4_66(node) = @c += 66; def u4_67(node) = @c += 67; def u4_68(node) = @c += 68; def u4_69(node) = @c += 69; def u4_70(node) = @c += 70; def u4_71(node) = @c += 71
  def u4_72(node) = @c += 72; def u4_73(node) = @c += 73; def u4_74(node) = @c += 74; def u4_75(node) = @c += 75; def u4_76(node) = @c += 76; def u4_77(node) = @c += 77; def u4_78(node) = @c += 78; def u4_79(node) = @c += 79
  def u4_80(node) = @c += 80; def u4_81(node) = @c += 81; def u4_82(node) = @c += 82; def u4_83(node) = @c += 83; def u4_84(node) = @c += 84; def u4_85(node) = @c += 85; def u4_86(node) = @c += 86; def u4_87(node) = @c += 87
  def u4_88(node) = @c += 88; def u4_89(node) = @c += 89; def u4_90(node) = @c += 90; def u4_91(node) = @c += 91; def u4_92(node) = @c += 92; def u4_93(node) = @c += 93; def u4_94(node) = @c += 94; def u4_95(node) = @c += 95
  def u4_96(node) = @c += 96; def u4_97(node) = @c += 97; def u4_98(node) = @c += 98; def u4_99(node) = @c += 99; def u4_100(node) = @c += 100; def u4_101(node) = @c += 101; def u4_102(node) = @c += 102; def u4_103(node) = @c += 103
  def u4_104(node) = @c += 104; def u4_105(node) = @c += 105; def u4_106(node) = @c += 106; def u4_107(node) = @c += 107; def u4_108(node) = @c += 108; def u4_109(node) = @c += 109
end
class DtaC5 < DtaBase
  def on_s(node) = @c += node.t.size + 5
  def u5_0(node) = @c += 0; def u5_1(node) = @c += 1; def u5_2(node) = @c += 2; def u5_3(node) = @c += 3; def u5_4(node) = @c += 4; def u5_5(node) = @c += 5; def u5_6(node) = @c += 6; def u5_7(node) = @c += 7
  def u5_8(node) = @c += 8; def u5_9(node) = @c += 9; def u5_10(node) = @c += 10; def u5_11(node) = @c += 11; def u5_12(node) = @c += 12; def u5_13(node) = @c += 13; def u5_14(node) = @c += 14; def u5_15(node) = @c += 15
  def u5_16(node) = @c += 16; def u5_17(node) = @c += 17; def u5_18(node) = @c += 18; def u5_19(node) = @c += 19; def u5_20(node) = @c += 20; def u5_21(node) = @c += 21; def u5_22(node) = @c += 22; def u5_23(node) = @c += 23
  def u5_24(node) = @c += 24; def u5_25(node) = @c += 25; def u5_26(node) = @c += 26; def u5_27(node) = @c += 27; def u5_28(node) = @c += 28; def u5_29(node) = @c += 29; def u5_30(node) = @c += 30; def u5_31(node) = @c += 31
  def u5_32(node) = @c += 32; def u5_33(node) = @c += 33; def u5_34(node) = @c += 34; def u5_35(node) = @c += 35; def u5_36(node) = @c += 36; def u5_37(node) = @c += 37; def u5_38(node) = @c += 38; def u5_39(node) = @c += 39
  def u5_40(node) = @c += 40; def u5_41(node) = @c += 41; def u5_42(node) = @c += 42; def u5_43(node) = @c += 43; def u5_44(node) = @c += 44; def u5_45(node) = @c += 45; def u5_46(node) = @c += 46; def u5_47(node) = @c += 47
  def u5_48(node) = @c += 48; def u5_49(node) = @c += 49; def u5_50(node) = @c += 50; def u5_51(node) = @c += 51; def u5_52(node) = @c += 52; def u5_53(node) = @c += 53; def u5_54(node) = @c += 54; def u5_55(node) = @c += 55
  def u5_56(node) = @c += 56; def u5_57(node) = @c += 57; def u5_58(node) = @c += 58; def u5_59(node) = @c += 59; def u5_60(node) = @c += 60; def u5_61(node) = @c += 61; def u5_62(node) = @c += 62; def u5_63(node) = @c += 63
  def u5_64(node) = @c += 64; def u5_65(node) = @c += 65; def u5_66(node) = @c += 66; def u5_67(node) = @c += 67; def u5_68(node) = @c += 68; def u5_69(node) = @c += 69; def u5_70(node) = @c += 70; def u5_71(node) = @c += 71
  def u5_72(node) = @c += 72; def u5_73(node) = @c += 73; def u5_74(node) = @c += 74; def u5_75(node) = @c += 75; def u5_76(node) = @c += 76; def u5_77(node) = @c += 77; def u5_78(node) = @c += 78; def u5_79(node) = @c += 79
  def u5_80(node) = @c += 80; def u5_81(node) = @c += 81; def u5_82(node) = @c += 82; def u5_83(node) = @c += 83; def u5_84(node) = @c += 84; def u5_85(node) = @c += 85; def u5_86(node) = @c += 86; def u5_87(node) = @c += 87
  def u5_88(node) = @c += 88; def u5_89(node) = @c += 89; def u5_90(node) = @c += 90; def u5_91(node) = @c += 91; def u5_92(node) = @c += 92; def u5_93(node) = @c += 93; def u5_94(node) = @c += 94; def u5_95(node) = @c += 95
  def u5_96(node) = @c += 96; def u5_97(node) = @c += 97; def u5_98(node) = @c += 98; def u5_99(node) = @c += 99; def u5_100(node) = @c += 100; def u5_101(node) = @c += 101; def u5_102(node) = @c += 102; def u5_103(node) = @c += 103
  def u5_104(node) = @c += 104; def u5_105(node) = @c += 105; def u5_106(node) = @c += 106; def u5_107(node) = @c += 107; def u5_108(node) = @c += 108; def u5_109(node) = @c += 109
end
class DtaC6 < DtaBase
  def on_s(node) = @c += node.t.size + 6
  def u6_0(node) = @c += 0; def u6_1(node) = @c += 1; def u6_2(node) = @c += 2; def u6_3(node) = @c += 3; def u6_4(node) = @c += 4; def u6_5(node) = @c += 5; def u6_6(node) = @c += 6; def u6_7(node) = @c += 7
  def u6_8(node) = @c += 8; def u6_9(node) = @c += 9; def u6_10(node) = @c += 10; def u6_11(node) = @c += 11; def u6_12(node) = @c += 12; def u6_13(node) = @c += 13; def u6_14(node) = @c += 14; def u6_15(node) = @c += 15
  def u6_16(node) = @c += 16; def u6_17(node) = @c += 17; def u6_18(node) = @c += 18; def u6_19(node) = @c += 19; def u6_20(node) = @c += 20; def u6_21(node) = @c += 21; def u6_22(node) = @c += 22; def u6_23(node) = @c += 23
  def u6_24(node) = @c += 24; def u6_25(node) = @c += 25; def u6_26(node) = @c += 26; def u6_27(node) = @c += 27; def u6_28(node) = @c += 28; def u6_29(node) = @c += 29; def u6_30(node) = @c += 30; def u6_31(node) = @c += 31
  def u6_32(node) = @c += 32; def u6_33(node) = @c += 33; def u6_34(node) = @c += 34; def u6_35(node) = @c += 35; def u6_36(node) = @c += 36; def u6_37(node) = @c += 37; def u6_38(node) = @c += 38; def u6_39(node) = @c += 39
  def u6_40(node) = @c += 40; def u6_41(node) = @c += 41; def u6_42(node) = @c += 42; def u6_43(node) = @c += 43; def u6_44(node) = @c += 44; def u6_45(node) = @c += 45; def u6_46(node) = @c += 46; def u6_47(node) = @c += 47
  def u6_48(node) = @c += 48; def u6_49(node) = @c += 49; def u6_50(node) = @c += 50; def u6_51(node) = @c += 51; def u6_52(node) = @c += 52; def u6_53(node) = @c += 53; def u6_54(node) = @c += 54; def u6_55(node) = @c += 55
  def u6_56(node) = @c += 56; def u6_57(node) = @c += 57; def u6_58(node) = @c += 58; def u6_59(node) = @c += 59; def u6_60(node) = @c += 60; def u6_61(node) = @c += 61; def u6_62(node) = @c += 62; def u6_63(node) = @c += 63
  def u6_64(node) = @c += 64; def u6_65(node) = @c += 65; def u6_66(node) = @c += 66; def u6_67(node) = @c += 67; def u6_68(node) = @c += 68; def u6_69(node) = @c += 69; def u6_70(node) = @c += 70; def u6_71(node) = @c += 71
  def u6_72(node) = @c += 72; def u6_73(node) = @c += 73; def u6_74(node) = @c += 74; def u6_75(node) = @c += 75; def u6_76(node) = @c += 76; def u6_77(node) = @c += 77; def u6_78(node) = @c += 78; def u6_79(node) = @c += 79
  def u6_80(node) = @c += 80; def u6_81(node) = @c += 81; def u6_82(node) = @c += 82; def u6_83(node) = @c += 83; def u6_84(node) = @c += 84; def u6_85(node) = @c += 85; def u6_86(node) = @c += 86; def u6_87(node) = @c += 87
  def u6_88(node) = @c += 88; def u6_89(node) = @c += 89; def u6_90(node) = @c += 90; def u6_91(node) = @c += 91; def u6_92(node) = @c += 92; def u6_93(node) = @c += 93; def u6_94(node) = @c += 94; def u6_95(node) = @c += 95
  def u6_96(node) = @c += 96; def u6_97(node) = @c += 97; def u6_98(node) = @c += 98; def u6_99(node) = @c += 99; def u6_100(node) = @c += 100; def u6_101(node) = @c += 101; def u6_102(node) = @c += 102; def u6_103(node) = @c += 103
  def u6_104(node) = @c += 104; def u6_105(node) = @c += 105; def u6_106(node) = @c += 106; def u6_107(node) = @c += 107; def u6_108(node) = @c += 108; def u6_109(node) = @c += 109
end
class DtaC7 < DtaBase
  def on_s(node) = @c += node.t.size + 7
  def on_any(node, k = 3) = super + 1
  def u7_0(node) = @c += 0; def u7_1(node) = @c += 1; def u7_2(node) = @c += 2; def u7_3(node) = @c += 3; def u7_4(node) = @c += 4; def u7_5(node) = @c += 5; def u7_6(node) = @c += 6; def u7_7(node) = @c += 7
  def u7_8(node) = @c += 8; def u7_9(node) = @c += 9; def u7_10(node) = @c += 10; def u7_11(node) = @c += 11; def u7_12(node) = @c += 12; def u7_13(node) = @c += 13; def u7_14(node) = @c += 14; def u7_15(node) = @c += 15
  def u7_16(node) = @c += 16; def u7_17(node) = @c += 17; def u7_18(node) = @c += 18; def u7_19(node) = @c += 19; def u7_20(node) = @c += 20; def u7_21(node) = @c += 21; def u7_22(node) = @c += 22; def u7_23(node) = @c += 23
  def u7_24(node) = @c += 24; def u7_25(node) = @c += 25; def u7_26(node) = @c += 26; def u7_27(node) = @c += 27; def u7_28(node) = @c += 28; def u7_29(node) = @c += 29; def u7_30(node) = @c += 30; def u7_31(node) = @c += 31
  def u7_32(node) = @c += 32; def u7_33(node) = @c += 33; def u7_34(node) = @c += 34; def u7_35(node) = @c += 35; def u7_36(node) = @c += 36; def u7_37(node) = @c += 37; def u7_38(node) = @c += 38; def u7_39(node) = @c += 39
  def u7_40(node) = @c += 40; def u7_41(node) = @c += 41; def u7_42(node) = @c += 42; def u7_43(node) = @c += 43; def u7_44(node) = @c += 44; def u7_45(node) = @c += 45; def u7_46(node) = @c += 46; def u7_47(node) = @c += 47
  def u7_48(node) = @c += 48; def u7_49(node) = @c += 49; def u7_50(node) = @c += 50; def u7_51(node) = @c += 51; def u7_52(node) = @c += 52; def u7_53(node) = @c += 53; def u7_54(node) = @c += 54; def u7_55(node) = @c += 55
  def u7_56(node) = @c += 56; def u7_57(node) = @c += 57; def u7_58(node) = @c += 58; def u7_59(node) = @c += 59; def u7_60(node) = @c += 60; def u7_61(node) = @c += 61; def u7_62(node) = @c += 62; def u7_63(node) = @c += 63
  def u7_64(node) = @c += 64; def u7_65(node) = @c += 65; def u7_66(node) = @c += 66; def u7_67(node) = @c += 67; def u7_68(node) = @c += 68; def u7_69(node) = @c += 69; def u7_70(node) = @c += 70; def u7_71(node) = @c += 71
  def u7_72(node) = @c += 72; def u7_73(node) = @c += 73; def u7_74(node) = @c += 74; def u7_75(node) = @c += 75; def u7_76(node) = @c += 76; def u7_77(node) = @c += 77; def u7_78(node) = @c += 78; def u7_79(node) = @c += 79
  def u7_80(node) = @c += 80; def u7_81(node) = @c += 81; def u7_82(node) = @c += 82; def u7_83(node) = @c += 83; def u7_84(node) = @c += 84; def u7_85(node) = @c += 85; def u7_86(node) = @c += 86; def u7_87(node) = @c += 87
  def u7_88(node) = @c += 88; def u7_89(node) = @c += 89; def u7_90(node) = @c += 90; def u7_91(node) = @c += 91; def u7_92(node) = @c += 92; def u7_93(node) = @c += 93; def u7_94(node) = @c += 94; def u7_95(node) = @c += 95
  def u7_96(node) = @c += 96; def u7_97(node) = @c += 97; def u7_98(node) = @c += 98; def u7_99(node) = @c += 99; def u7_100(node) = @c += 100; def u7_101(node) = @c += 101; def u7_102(node) = @c += 102; def u7_103(node) = @c += 103
  def u7_104(node) = @c += 104; def u7_105(node) = @c += 105; def u7_106(node) = @c += 106; def u7_107(node) = @c += 107; def u7_108(node) = @c += 108; def u7_109(node) = @c += 109
end
class DtaC8 < DtaBase
  def on_s(node) = @c += node.t.size + 8
  def u8_0(node) = @c += 0; def u8_1(node) = @c += 1; def u8_2(node) = @c += 2; def u8_3(node) = @c += 3; def u8_4(node) = @c += 4; def u8_5(node) = @c += 5; def u8_6(node) = @c += 6; def u8_7(node) = @c += 7
  def u8_8(node) = @c += 8; def u8_9(node) = @c += 9; def u8_10(node) = @c += 10; def u8_11(node) = @c += 11; def u8_12(node) = @c += 12; def u8_13(node) = @c += 13; def u8_14(node) = @c += 14; def u8_15(node) = @c += 15
  def u8_16(node) = @c += 16; def u8_17(node) = @c += 17; def u8_18(node) = @c += 18; def u8_19(node) = @c += 19; def u8_20(node) = @c += 20; def u8_21(node) = @c += 21; def u8_22(node) = @c += 22; def u8_23(node) = @c += 23
  def u8_24(node) = @c += 24; def u8_25(node) = @c += 25; def u8_26(node) = @c += 26; def u8_27(node) = @c += 27; def u8_28(node) = @c += 28; def u8_29(node) = @c += 29; def u8_30(node) = @c += 30; def u8_31(node) = @c += 31
  def u8_32(node) = @c += 32; def u8_33(node) = @c += 33; def u8_34(node) = @c += 34; def u8_35(node) = @c += 35; def u8_36(node) = @c += 36; def u8_37(node) = @c += 37; def u8_38(node) = @c += 38; def u8_39(node) = @c += 39
  def u8_40(node) = @c += 40; def u8_41(node) = @c += 41; def u8_42(node) = @c += 42; def u8_43(node) = @c += 43; def u8_44(node) = @c += 44; def u8_45(node) = @c += 45; def u8_46(node) = @c += 46; def u8_47(node) = @c += 47
  def u8_48(node) = @c += 48; def u8_49(node) = @c += 49; def u8_50(node) = @c += 50; def u8_51(node) = @c += 51; def u8_52(node) = @c += 52; def u8_53(node) = @c += 53; def u8_54(node) = @c += 54; def u8_55(node) = @c += 55
  def u8_56(node) = @c += 56; def u8_57(node) = @c += 57; def u8_58(node) = @c += 58; def u8_59(node) = @c += 59; def u8_60(node) = @c += 60; def u8_61(node) = @c += 61; def u8_62(node) = @c += 62; def u8_63(node) = @c += 63
  def u8_64(node) = @c += 64; def u8_65(node) = @c += 65; def u8_66(node) = @c += 66; def u8_67(node) = @c += 67; def u8_68(node) = @c += 68; def u8_69(node) = @c += 69; def u8_70(node) = @c += 70; def u8_71(node) = @c += 71
  def u8_72(node) = @c += 72; def u8_73(node) = @c += 73; def u8_74(node) = @c += 74; def u8_75(node) = @c += 75; def u8_76(node) = @c += 76; def u8_77(node) = @c += 77; def u8_78(node) = @c += 78; def u8_79(node) = @c += 79
  def u8_80(node) = @c += 80; def u8_81(node) = @c += 81; def u8_82(node) = @c += 82; def u8_83(node) = @c += 83; def u8_84(node) = @c += 84; def u8_85(node) = @c += 85; def u8_86(node) = @c += 86; def u8_87(node) = @c += 87
  def u8_88(node) = @c += 88; def u8_89(node) = @c += 89; def u8_90(node) = @c += 90; def u8_91(node) = @c += 91; def u8_92(node) = @c += 92; def u8_93(node) = @c += 93; def u8_94(node) = @c += 94; def u8_95(node) = @c += 95
  def u8_96(node) = @c += 96; def u8_97(node) = @c += 97; def u8_98(node) = @c += 98; def u8_99(node) = @c += 99; def u8_100(node) = @c += 100; def u8_101(node) = @c += 101; def u8_102(node) = @c += 102; def u8_103(node) = @c += 103
  def u8_104(node) = @c += 104; def u8_105(node) = @c += 105; def u8_106(node) = @c += 106; def u8_107(node) = @c += 107; def u8_108(node) = @c += 108; def u8_109(node) = @c += 109
end
class DtaC9 < DtaBase
  def on_s(node) = @c += node.t.size + 9
  def u9_0(node) = @c += 0; def u9_1(node) = @c += 1; def u9_2(node) = @c += 2; def u9_3(node) = @c += 3; def u9_4(node) = @c += 4; def u9_5(node) = @c += 5; def u9_6(node) = @c += 6; def u9_7(node) = @c += 7
  def u9_8(node) = @c += 8; def u9_9(node) = @c += 9; def u9_10(node) = @c += 10; def u9_11(node) = @c += 11; def u9_12(node) = @c += 12; def u9_13(node) = @c += 13; def u9_14(node) = @c += 14; def u9_15(node) = @c += 15
  def u9_16(node) = @c += 16; def u9_17(node) = @c += 17; def u9_18(node) = @c += 18; def u9_19(node) = @c += 19; def u9_20(node) = @c += 20; def u9_21(node) = @c += 21; def u9_22(node) = @c += 22; def u9_23(node) = @c += 23
  def u9_24(node) = @c += 24; def u9_25(node) = @c += 25; def u9_26(node) = @c += 26; def u9_27(node) = @c += 27; def u9_28(node) = @c += 28; def u9_29(node) = @c += 29; def u9_30(node) = @c += 30; def u9_31(node) = @c += 31
  def u9_32(node) = @c += 32; def u9_33(node) = @c += 33; def u9_34(node) = @c += 34; def u9_35(node) = @c += 35; def u9_36(node) = @c += 36; def u9_37(node) = @c += 37; def u9_38(node) = @c += 38; def u9_39(node) = @c += 39
  def u9_40(node) = @c += 40; def u9_41(node) = @c += 41; def u9_42(node) = @c += 42; def u9_43(node) = @c += 43; def u9_44(node) = @c += 44; def u9_45(node) = @c += 45; def u9_46(node) = @c += 46; def u9_47(node) = @c += 47
  def u9_48(node) = @c += 48; def u9_49(node) = @c += 49; def u9_50(node) = @c += 50; def u9_51(node) = @c += 51; def u9_52(node) = @c += 52; def u9_53(node) = @c += 53; def u9_54(node) = @c += 54; def u9_55(node) = @c += 55
  def u9_56(node) = @c += 56; def u9_57(node) = @c += 57; def u9_58(node) = @c += 58; def u9_59(node) = @c += 59; def u9_60(node) = @c += 60; def u9_61(node) = @c += 61; def u9_62(node) = @c += 62; def u9_63(node) = @c += 63
  def u9_64(node) = @c += 64; def u9_65(node) = @c += 65; def u9_66(node) = @c += 66; def u9_67(node) = @c += 67; def u9_68(node) = @c += 68; def u9_69(node) = @c += 69; def u9_70(node) = @c += 70; def u9_71(node) = @c += 71
  def u9_72(node) = @c += 72; def u9_73(node) = @c += 73; def u9_74(node) = @c += 74; def u9_75(node) = @c += 75; def u9_76(node) = @c += 76; def u9_77(node) = @c += 77; def u9_78(node) = @c += 78; def u9_79(node) = @c += 79
  def u9_80(node) = @c += 80; def u9_81(node) = @c += 81; def u9_82(node) = @c += 82; def u9_83(node) = @c += 83; def u9_84(node) = @c += 84; def u9_85(node) = @c += 85; def u9_86(node) = @c += 86; def u9_87(node) = @c += 87
  def u9_88(node) = @c += 88; def u9_89(node) = @c += 89; def u9_90(node) = @c += 90; def u9_91(node) = @c += 91; def u9_92(node) = @c += 92; def u9_93(node) = @c += 93; def u9_94(node) = @c += 94; def u9_95(node) = @c += 95
  def u9_96(node) = @c += 96; def u9_97(node) = @c += 97; def u9_98(node) = @c += 98; def u9_99(node) = @c += 99; def u9_100(node) = @c += 100; def u9_101(node) = @c += 101; def u9_102(node) = @c += 102; def u9_103(node) = @c += 103
  def u9_104(node) = @c += 104; def u9_105(node) = @c += 105; def u9_106(node) = @c += 106; def u9_107(node) = @c += 107; def u9_108(node) = @c += 108; def u9_109(node) = @c += 109
end
class DtaC10 < DtaBase
  def on_s(node) = @c += node.t.size + 10
  def u10_0(node) = @c += 0; def u10_1(node) = @c += 1; def u10_2(node) = @c += 2; def u10_3(node) = @c += 3; def u10_4(node) = @c += 4; def u10_5(node) = @c += 5; def u10_6(node) = @c += 6; def u10_7(node) = @c += 7
  def u10_8(node) = @c += 8; def u10_9(node) = @c += 9; def u10_10(node) = @c += 10; def u10_11(node) = @c += 11; def u10_12(node) = @c += 12; def u10_13(node) = @c += 13; def u10_14(node) = @c += 14; def u10_15(node) = @c += 15
  def u10_16(node) = @c += 16; def u10_17(node) = @c += 17; def u10_18(node) = @c += 18; def u10_19(node) = @c += 19; def u10_20(node) = @c += 20; def u10_21(node) = @c += 21; def u10_22(node) = @c += 22; def u10_23(node) = @c += 23
  def u10_24(node) = @c += 24; def u10_25(node) = @c += 25; def u10_26(node) = @c += 26; def u10_27(node) = @c += 27; def u10_28(node) = @c += 28; def u10_29(node) = @c += 29; def u10_30(node) = @c += 30; def u10_31(node) = @c += 31
  def u10_32(node) = @c += 32; def u10_33(node) = @c += 33; def u10_34(node) = @c += 34; def u10_35(node) = @c += 35; def u10_36(node) = @c += 36; def u10_37(node) = @c += 37; def u10_38(node) = @c += 38; def u10_39(node) = @c += 39
  def u10_40(node) = @c += 40; def u10_41(node) = @c += 41; def u10_42(node) = @c += 42; def u10_43(node) = @c += 43; def u10_44(node) = @c += 44; def u10_45(node) = @c += 45; def u10_46(node) = @c += 46; def u10_47(node) = @c += 47
  def u10_48(node) = @c += 48; def u10_49(node) = @c += 49; def u10_50(node) = @c += 50; def u10_51(node) = @c += 51; def u10_52(node) = @c += 52; def u10_53(node) = @c += 53; def u10_54(node) = @c += 54; def u10_55(node) = @c += 55
  def u10_56(node) = @c += 56; def u10_57(node) = @c += 57; def u10_58(node) = @c += 58; def u10_59(node) = @c += 59; def u10_60(node) = @c += 60; def u10_61(node) = @c += 61; def u10_62(node) = @c += 62; def u10_63(node) = @c += 63
  def u10_64(node) = @c += 64; def u10_65(node) = @c += 65; def u10_66(node) = @c += 66; def u10_67(node) = @c += 67; def u10_68(node) = @c += 68; def u10_69(node) = @c += 69; def u10_70(node) = @c += 70; def u10_71(node) = @c += 71
  def u10_72(node) = @c += 72; def u10_73(node) = @c += 73; def u10_74(node) = @c += 74; def u10_75(node) = @c += 75; def u10_76(node) = @c += 76; def u10_77(node) = @c += 77; def u10_78(node) = @c += 78; def u10_79(node) = @c += 79
  def u10_80(node) = @c += 80; def u10_81(node) = @c += 81; def u10_82(node) = @c += 82; def u10_83(node) = @c += 83; def u10_84(node) = @c += 84; def u10_85(node) = @c += 85; def u10_86(node) = @c += 86; def u10_87(node) = @c += 87
  def u10_88(node) = @c += 88; def u10_89(node) = @c += 89; def u10_90(node) = @c += 90; def u10_91(node) = @c += 91; def u10_92(node) = @c += 92; def u10_93(node) = @c += 93; def u10_94(node) = @c += 94; def u10_95(node) = @c += 95
  def u10_96(node) = @c += 96; def u10_97(node) = @c += 97; def u10_98(node) = @c += 98; def u10_99(node) = @c += 99; def u10_100(node) = @c += 100; def u10_101(node) = @c += 101; def u10_102(node) = @c += 102; def u10_103(node) = @c += 103
  def u10_104(node) = @c += 104; def u10_105(node) = @c += 105; def u10_106(node) = @c += 106; def u10_107(node) = @c += 107; def u10_108(node) = @c += 108; def u10_109(node) = @c += 109
end
class DtaC11 < DtaBase
  def on_s(node) = @c += node.t.size + 11
  def u11_0(node) = @c += 0; def u11_1(node) = @c += 1; def u11_2(node) = @c += 2; def u11_3(node) = @c += 3; def u11_4(node) = @c += 4; def u11_5(node) = @c += 5; def u11_6(node) = @c += 6; def u11_7(node) = @c += 7
  def u11_8(node) = @c += 8; def u11_9(node) = @c += 9; def u11_10(node) = @c += 10; def u11_11(node) = @c += 11; def u11_12(node) = @c += 12; def u11_13(node) = @c += 13; def u11_14(node) = @c += 14; def u11_15(node) = @c += 15
  def u11_16(node) = @c += 16; def u11_17(node) = @c += 17; def u11_18(node) = @c += 18; def u11_19(node) = @c += 19; def u11_20(node) = @c += 20; def u11_21(node) = @c += 21; def u11_22(node) = @c += 22; def u11_23(node) = @c += 23
  def u11_24(node) = @c += 24; def u11_25(node) = @c += 25; def u11_26(node) = @c += 26; def u11_27(node) = @c += 27; def u11_28(node) = @c += 28; def u11_29(node) = @c += 29; def u11_30(node) = @c += 30; def u11_31(node) = @c += 31
  def u11_32(node) = @c += 32; def u11_33(node) = @c += 33; def u11_34(node) = @c += 34; def u11_35(node) = @c += 35; def u11_36(node) = @c += 36; def u11_37(node) = @c += 37; def u11_38(node) = @c += 38; def u11_39(node) = @c += 39
  def u11_40(node) = @c += 40; def u11_41(node) = @c += 41; def u11_42(node) = @c += 42; def u11_43(node) = @c += 43; def u11_44(node) = @c += 44; def u11_45(node) = @c += 45; def u11_46(node) = @c += 46; def u11_47(node) = @c += 47
  def u11_48(node) = @c += 48; def u11_49(node) = @c += 49; def u11_50(node) = @c += 50; def u11_51(node) = @c += 51; def u11_52(node) = @c += 52; def u11_53(node) = @c += 53; def u11_54(node) = @c += 54; def u11_55(node) = @c += 55
  def u11_56(node) = @c += 56; def u11_57(node) = @c += 57; def u11_58(node) = @c += 58; def u11_59(node) = @c += 59; def u11_60(node) = @c += 60; def u11_61(node) = @c += 61; def u11_62(node) = @c += 62; def u11_63(node) = @c += 63
  def u11_64(node) = @c += 64; def u11_65(node) = @c += 65; def u11_66(node) = @c += 66; def u11_67(node) = @c += 67; def u11_68(node) = @c += 68; def u11_69(node) = @c += 69; def u11_70(node) = @c += 70; def u11_71(node) = @c += 71
  def u11_72(node) = @c += 72; def u11_73(node) = @c += 73; def u11_74(node) = @c += 74; def u11_75(node) = @c += 75; def u11_76(node) = @c += 76; def u11_77(node) = @c += 77; def u11_78(node) = @c += 78; def u11_79(node) = @c += 79
  def u11_80(node) = @c += 80; def u11_81(node) = @c += 81; def u11_82(node) = @c += 82; def u11_83(node) = @c += 83; def u11_84(node) = @c += 84; def u11_85(node) = @c += 85; def u11_86(node) = @c += 86; def u11_87(node) = @c += 87
  def u11_88(node) = @c += 88; def u11_89(node) = @c += 89; def u11_90(node) = @c += 90; def u11_91(node) = @c += 91; def u11_92(node) = @c += 92; def u11_93(node) = @c += 93; def u11_94(node) = @c += 94; def u11_95(node) = @c += 95
  def u11_96(node) = @c += 96; def u11_97(node) = @c += 97; def u11_98(node) = @c += 98; def u11_99(node) = @c += 99; def u11_100(node) = @c += 100; def u11_101(node) = @c += 101; def u11_102(node) = @c += 102; def u11_103(node) = @c += 103
  def u11_104(node) = @c += 104; def u11_105(node) = @c += 105; def u11_106(node) = @c += 106; def u11_107(node) = @c += 107; def u11_108(node) = @c += 108; def u11_109(node) = @c += 109
end
class DtaC12 < DtaBase
  def on_s(node) = @c += node.t.size + 12
  def u12_0(node) = @c += 0; def u12_1(node) = @c += 1; def u12_2(node) = @c += 2; def u12_3(node) = @c += 3; def u12_4(node) = @c += 4; def u12_5(node) = @c += 5; def u12_6(node) = @c += 6; def u12_7(node) = @c += 7
  def u12_8(node) = @c += 8; def u12_9(node) = @c += 9; def u12_10(node) = @c += 10; def u12_11(node) = @c += 11; def u12_12(node) = @c += 12; def u12_13(node) = @c += 13; def u12_14(node) = @c += 14; def u12_15(node) = @c += 15
  def u12_16(node) = @c += 16; def u12_17(node) = @c += 17; def u12_18(node) = @c += 18; def u12_19(node) = @c += 19; def u12_20(node) = @c += 20; def u12_21(node) = @c += 21; def u12_22(node) = @c += 22; def u12_23(node) = @c += 23
  def u12_24(node) = @c += 24; def u12_25(node) = @c += 25; def u12_26(node) = @c += 26; def u12_27(node) = @c += 27; def u12_28(node) = @c += 28; def u12_29(node) = @c += 29; def u12_30(node) = @c += 30; def u12_31(node) = @c += 31
  def u12_32(node) = @c += 32; def u12_33(node) = @c += 33; def u12_34(node) = @c += 34; def u12_35(node) = @c += 35; def u12_36(node) = @c += 36; def u12_37(node) = @c += 37; def u12_38(node) = @c += 38; def u12_39(node) = @c += 39
  def u12_40(node) = @c += 40; def u12_41(node) = @c += 41; def u12_42(node) = @c += 42; def u12_43(node) = @c += 43; def u12_44(node) = @c += 44; def u12_45(node) = @c += 45; def u12_46(node) = @c += 46; def u12_47(node) = @c += 47
  def u12_48(node) = @c += 48; def u12_49(node) = @c += 49; def u12_50(node) = @c += 50; def u12_51(node) = @c += 51; def u12_52(node) = @c += 52; def u12_53(node) = @c += 53; def u12_54(node) = @c += 54; def u12_55(node) = @c += 55
  def u12_56(node) = @c += 56; def u12_57(node) = @c += 57; def u12_58(node) = @c += 58; def u12_59(node) = @c += 59; def u12_60(node) = @c += 60; def u12_61(node) = @c += 61; def u12_62(node) = @c += 62; def u12_63(node) = @c += 63
  def u12_64(node) = @c += 64; def u12_65(node) = @c += 65; def u12_66(node) = @c += 66; def u12_67(node) = @c += 67; def u12_68(node) = @c += 68; def u12_69(node) = @c += 69; def u12_70(node) = @c += 70; def u12_71(node) = @c += 71
  def u12_72(node) = @c += 72; def u12_73(node) = @c += 73; def u12_74(node) = @c += 74; def u12_75(node) = @c += 75; def u12_76(node) = @c += 76; def u12_77(node) = @c += 77; def u12_78(node) = @c += 78; def u12_79(node) = @c += 79
  def u12_80(node) = @c += 80; def u12_81(node) = @c += 81; def u12_82(node) = @c += 82; def u12_83(node) = @c += 83; def u12_84(node) = @c += 84; def u12_85(node) = @c += 85; def u12_86(node) = @c += 86; def u12_87(node) = @c += 87
  def u12_88(node) = @c += 88; def u12_89(node) = @c += 89; def u12_90(node) = @c += 90; def u12_91(node) = @c += 91; def u12_92(node) = @c += 92; def u12_93(node) = @c += 93; def u12_94(node) = @c += 94; def u12_95(node) = @c += 95
  def u12_96(node) = @c += 96; def u12_97(node) = @c += 97; def u12_98(node) = @c += 98; def u12_99(node) = @c += 99; def u12_100(node) = @c += 100; def u12_101(node) = @c += 101; def u12_102(node) = @c += 102; def u12_103(node) = @c += 103
  def u12_104(node) = @c += 104; def u12_105(node) = @c += 105; def u12_106(node) = @c += 106; def u12_107(node) = @c += 107; def u12_108(node) = @c += 108; def u12_109(node) = @c += 109
end
class DtaC13 < DtaBase
  def on_s(node) = @c += node.t.size + 13
  def u13_0(node) = @c += 0; def u13_1(node) = @c += 1; def u13_2(node) = @c += 2; def u13_3(node) = @c += 3; def u13_4(node) = @c += 4; def u13_5(node) = @c += 5; def u13_6(node) = @c += 6; def u13_7(node) = @c += 7
  def u13_8(node) = @c += 8; def u13_9(node) = @c += 9; def u13_10(node) = @c += 10; def u13_11(node) = @c += 11; def u13_12(node) = @c += 12; def u13_13(node) = @c += 13; def u13_14(node) = @c += 14; def u13_15(node) = @c += 15
  def u13_16(node) = @c += 16; def u13_17(node) = @c += 17; def u13_18(node) = @c += 18; def u13_19(node) = @c += 19; def u13_20(node) = @c += 20; def u13_21(node) = @c += 21; def u13_22(node) = @c += 22; def u13_23(node) = @c += 23
  def u13_24(node) = @c += 24; def u13_25(node) = @c += 25; def u13_26(node) = @c += 26; def u13_27(node) = @c += 27; def u13_28(node) = @c += 28; def u13_29(node) = @c += 29; def u13_30(node) = @c += 30; def u13_31(node) = @c += 31
  def u13_32(node) = @c += 32; def u13_33(node) = @c += 33; def u13_34(node) = @c += 34; def u13_35(node) = @c += 35; def u13_36(node) = @c += 36; def u13_37(node) = @c += 37; def u13_38(node) = @c += 38; def u13_39(node) = @c += 39
  def u13_40(node) = @c += 40; def u13_41(node) = @c += 41; def u13_42(node) = @c += 42; def u13_43(node) = @c += 43; def u13_44(node) = @c += 44; def u13_45(node) = @c += 45; def u13_46(node) = @c += 46; def u13_47(node) = @c += 47
  def u13_48(node) = @c += 48; def u13_49(node) = @c += 49; def u13_50(node) = @c += 50; def u13_51(node) = @c += 51; def u13_52(node) = @c += 52; def u13_53(node) = @c += 53; def u13_54(node) = @c += 54; def u13_55(node) = @c += 55
  def u13_56(node) = @c += 56; def u13_57(node) = @c += 57; def u13_58(node) = @c += 58; def u13_59(node) = @c += 59; def u13_60(node) = @c += 60; def u13_61(node) = @c += 61; def u13_62(node) = @c += 62; def u13_63(node) = @c += 63
  def u13_64(node) = @c += 64; def u13_65(node) = @c += 65; def u13_66(node) = @c += 66; def u13_67(node) = @c += 67; def u13_68(node) = @c += 68; def u13_69(node) = @c += 69; def u13_70(node) = @c += 70; def u13_71(node) = @c += 71
  def u13_72(node) = @c += 72; def u13_73(node) = @c += 73; def u13_74(node) = @c += 74; def u13_75(node) = @c += 75; def u13_76(node) = @c += 76; def u13_77(node) = @c += 77; def u13_78(node) = @c += 78; def u13_79(node) = @c += 79
  def u13_80(node) = @c += 80; def u13_81(node) = @c += 81; def u13_82(node) = @c += 82; def u13_83(node) = @c += 83; def u13_84(node) = @c += 84; def u13_85(node) = @c += 85; def u13_86(node) = @c += 86; def u13_87(node) = @c += 87
  def u13_88(node) = @c += 88; def u13_89(node) = @c += 89; def u13_90(node) = @c += 90; def u13_91(node) = @c += 91; def u13_92(node) = @c += 92; def u13_93(node) = @c += 93; def u13_94(node) = @c += 94; def u13_95(node) = @c += 95
  def u13_96(node) = @c += 96; def u13_97(node) = @c += 97; def u13_98(node) = @c += 98; def u13_99(node) = @c += 99; def u13_100(node) = @c += 100; def u13_101(node) = @c += 101; def u13_102(node) = @c += 102; def u13_103(node) = @c += 103
  def u13_104(node) = @c += 104; def u13_105(node) = @c += 105; def u13_106(node) = @c += 106; def u13_107(node) = @c += 107; def u13_108(node) = @c += 108; def u13_109(node) = @c += 109
end
class DtaC14 < DtaBase
  def on_s(node) = @c += node.t.size + 14
  def on_any(node, k = 3) = super + 1
  def u14_0(node) = @c += 0; def u14_1(node) = @c += 1; def u14_2(node) = @c += 2; def u14_3(node) = @c += 3; def u14_4(node) = @c += 4; def u14_5(node) = @c += 5; def u14_6(node) = @c += 6; def u14_7(node) = @c += 7
  def u14_8(node) = @c += 8; def u14_9(node) = @c += 9; def u14_10(node) = @c += 10; def u14_11(node) = @c += 11; def u14_12(node) = @c += 12; def u14_13(node) = @c += 13; def u14_14(node) = @c += 14; def u14_15(node) = @c += 15
  def u14_16(node) = @c += 16; def u14_17(node) = @c += 17; def u14_18(node) = @c += 18; def u14_19(node) = @c += 19; def u14_20(node) = @c += 20; def u14_21(node) = @c += 21; def u14_22(node) = @c += 22; def u14_23(node) = @c += 23
  def u14_24(node) = @c += 24; def u14_25(node) = @c += 25; def u14_26(node) = @c += 26; def u14_27(node) = @c += 27; def u14_28(node) = @c += 28; def u14_29(node) = @c += 29; def u14_30(node) = @c += 30; def u14_31(node) = @c += 31
  def u14_32(node) = @c += 32; def u14_33(node) = @c += 33; def u14_34(node) = @c += 34; def u14_35(node) = @c += 35; def u14_36(node) = @c += 36; def u14_37(node) = @c += 37; def u14_38(node) = @c += 38; def u14_39(node) = @c += 39
  def u14_40(node) = @c += 40; def u14_41(node) = @c += 41; def u14_42(node) = @c += 42; def u14_43(node) = @c += 43; def u14_44(node) = @c += 44; def u14_45(node) = @c += 45; def u14_46(node) = @c += 46; def u14_47(node) = @c += 47
  def u14_48(node) = @c += 48; def u14_49(node) = @c += 49; def u14_50(node) = @c += 50; def u14_51(node) = @c += 51; def u14_52(node) = @c += 52; def u14_53(node) = @c += 53; def u14_54(node) = @c += 54; def u14_55(node) = @c += 55
  def u14_56(node) = @c += 56; def u14_57(node) = @c += 57; def u14_58(node) = @c += 58; def u14_59(node) = @c += 59; def u14_60(node) = @c += 60; def u14_61(node) = @c += 61; def u14_62(node) = @c += 62; def u14_63(node) = @c += 63
  def u14_64(node) = @c += 64; def u14_65(node) = @c += 65; def u14_66(node) = @c += 66; def u14_67(node) = @c += 67; def u14_68(node) = @c += 68; def u14_69(node) = @c += 69; def u14_70(node) = @c += 70; def u14_71(node) = @c += 71
  def u14_72(node) = @c += 72; def u14_73(node) = @c += 73; def u14_74(node) = @c += 74; def u14_75(node) = @c += 75; def u14_76(node) = @c += 76; def u14_77(node) = @c += 77; def u14_78(node) = @c += 78; def u14_79(node) = @c += 79
  def u14_80(node) = @c += 80; def u14_81(node) = @c += 81; def u14_82(node) = @c += 82; def u14_83(node) = @c += 83; def u14_84(node) = @c += 84; def u14_85(node) = @c += 85; def u14_86(node) = @c += 86; def u14_87(node) = @c += 87
  def u14_88(node) = @c += 88; def u14_89(node) = @c += 89; def u14_90(node) = @c += 90; def u14_91(node) = @c += 91; def u14_92(node) = @c += 92; def u14_93(node) = @c += 93; def u14_94(node) = @c += 94; def u14_95(node) = @c += 95
  def u14_96(node) = @c += 96; def u14_97(node) = @c += 97; def u14_98(node) = @c += 98; def u14_99(node) = @c += 99; def u14_100(node) = @c += 100; def u14_101(node) = @c += 101; def u14_102(node) = @c += 102; def u14_103(node) = @c += 103
  def u14_104(node) = @c += 104; def u14_105(node) = @c += 105; def u14_106(node) = @c += 106; def u14_107(node) = @c += 107; def u14_108(node) = @c += 108; def u14_109(node) = @c += 109
end
class DtaC15 < DtaBase
  def on_s(node) = @c += node.t.size + 15
  def u15_0(node) = @c += 0; def u15_1(node) = @c += 1; def u15_2(node) = @c += 2; def u15_3(node) = @c += 3; def u15_4(node) = @c += 4; def u15_5(node) = @c += 5; def u15_6(node) = @c += 6; def u15_7(node) = @c += 7
  def u15_8(node) = @c += 8; def u15_9(node) = @c += 9; def u15_10(node) = @c += 10; def u15_11(node) = @c += 11; def u15_12(node) = @c += 12; def u15_13(node) = @c += 13; def u15_14(node) = @c += 14; def u15_15(node) = @c += 15
  def u15_16(node) = @c += 16; def u15_17(node) = @c += 17; def u15_18(node) = @c += 18; def u15_19(node) = @c += 19; def u15_20(node) = @c += 20; def u15_21(node) = @c += 21; def u15_22(node) = @c += 22; def u15_23(node) = @c += 23
  def u15_24(node) = @c += 24; def u15_25(node) = @c += 25; def u15_26(node) = @c += 26; def u15_27(node) = @c += 27; def u15_28(node) = @c += 28; def u15_29(node) = @c += 29; def u15_30(node) = @c += 30; def u15_31(node) = @c += 31
  def u15_32(node) = @c += 32; def u15_33(node) = @c += 33; def u15_34(node) = @c += 34; def u15_35(node) = @c += 35; def u15_36(node) = @c += 36; def u15_37(node) = @c += 37; def u15_38(node) = @c += 38; def u15_39(node) = @c += 39
  def u15_40(node) = @c += 40; def u15_41(node) = @c += 41; def u15_42(node) = @c += 42; def u15_43(node) = @c += 43; def u15_44(node) = @c += 44; def u15_45(node) = @c += 45; def u15_46(node) = @c += 46; def u15_47(node) = @c += 47
  def u15_48(node) = @c += 48; def u15_49(node) = @c += 49; def u15_50(node) = @c += 50; def u15_51(node) = @c += 51; def u15_52(node) = @c += 52; def u15_53(node) = @c += 53; def u15_54(node) = @c += 54; def u15_55(node) = @c += 55
  def u15_56(node) = @c += 56; def u15_57(node) = @c += 57; def u15_58(node) = @c += 58; def u15_59(node) = @c += 59; def u15_60(node) = @c += 60; def u15_61(node) = @c += 61; def u15_62(node) = @c += 62; def u15_63(node) = @c += 63
  def u15_64(node) = @c += 64; def u15_65(node) = @c += 65; def u15_66(node) = @c += 66; def u15_67(node) = @c += 67; def u15_68(node) = @c += 68; def u15_69(node) = @c += 69; def u15_70(node) = @c += 70; def u15_71(node) = @c += 71
  def u15_72(node) = @c += 72; def u15_73(node) = @c += 73; def u15_74(node) = @c += 74; def u15_75(node) = @c += 75; def u15_76(node) = @c += 76; def u15_77(node) = @c += 77; def u15_78(node) = @c += 78; def u15_79(node) = @c += 79
  def u15_80(node) = @c += 80; def u15_81(node) = @c += 81; def u15_82(node) = @c += 82; def u15_83(node) = @c += 83; def u15_84(node) = @c += 84; def u15_85(node) = @c += 85; def u15_86(node) = @c += 86; def u15_87(node) = @c += 87
  def u15_88(node) = @c += 88; def u15_89(node) = @c += 89; def u15_90(node) = @c += 90; def u15_91(node) = @c += 91; def u15_92(node) = @c += 92; def u15_93(node) = @c += 93; def u15_94(node) = @c += 94; def u15_95(node) = @c += 95
  def u15_96(node) = @c += 96; def u15_97(node) = @c += 97; def u15_98(node) = @c += 98; def u15_99(node) = @c += 99; def u15_100(node) = @c += 100; def u15_101(node) = @c += 101; def u15_102(node) = @c += 102; def u15_103(node) = @c += 103
  def u15_104(node) = @c += 104; def u15_105(node) = @c += 105; def u15_106(node) = @c += 106; def u15_107(node) = @c += 107; def u15_108(node) = @c += 108; def u15_109(node) = @c += 109
end
class DtaC16 < DtaBase
  def on_s(node) = @c += node.t.size + 16
  def u16_0(node) = @c += 0; def u16_1(node) = @c += 1; def u16_2(node) = @c += 2; def u16_3(node) = @c += 3; def u16_4(node) = @c += 4; def u16_5(node) = @c += 5; def u16_6(node) = @c += 6; def u16_7(node) = @c += 7
  def u16_8(node) = @c += 8; def u16_9(node) = @c += 9; def u16_10(node) = @c += 10; def u16_11(node) = @c += 11; def u16_12(node) = @c += 12; def u16_13(node) = @c += 13; def u16_14(node) = @c += 14; def u16_15(node) = @c += 15
  def u16_16(node) = @c += 16; def u16_17(node) = @c += 17; def u16_18(node) = @c += 18; def u16_19(node) = @c += 19; def u16_20(node) = @c += 20; def u16_21(node) = @c += 21; def u16_22(node) = @c += 22; def u16_23(node) = @c += 23
  def u16_24(node) = @c += 24; def u16_25(node) = @c += 25; def u16_26(node) = @c += 26; def u16_27(node) = @c += 27; def u16_28(node) = @c += 28; def u16_29(node) = @c += 29; def u16_30(node) = @c += 30; def u16_31(node) = @c += 31
  def u16_32(node) = @c += 32; def u16_33(node) = @c += 33; def u16_34(node) = @c += 34; def u16_35(node) = @c += 35; def u16_36(node) = @c += 36; def u16_37(node) = @c += 37; def u16_38(node) = @c += 38; def u16_39(node) = @c += 39
  def u16_40(node) = @c += 40; def u16_41(node) = @c += 41; def u16_42(node) = @c += 42; def u16_43(node) = @c += 43; def u16_44(node) = @c += 44; def u16_45(node) = @c += 45; def u16_46(node) = @c += 46; def u16_47(node) = @c += 47
  def u16_48(node) = @c += 48; def u16_49(node) = @c += 49; def u16_50(node) = @c += 50; def u16_51(node) = @c += 51; def u16_52(node) = @c += 52; def u16_53(node) = @c += 53; def u16_54(node) = @c += 54; def u16_55(node) = @c += 55
  def u16_56(node) = @c += 56; def u16_57(node) = @c += 57; def u16_58(node) = @c += 58; def u16_59(node) = @c += 59; def u16_60(node) = @c += 60; def u16_61(node) = @c += 61; def u16_62(node) = @c += 62; def u16_63(node) = @c += 63
  def u16_64(node) = @c += 64; def u16_65(node) = @c += 65; def u16_66(node) = @c += 66; def u16_67(node) = @c += 67; def u16_68(node) = @c += 68; def u16_69(node) = @c += 69; def u16_70(node) = @c += 70; def u16_71(node) = @c += 71
  def u16_72(node) = @c += 72; def u16_73(node) = @c += 73; def u16_74(node) = @c += 74; def u16_75(node) = @c += 75; def u16_76(node) = @c += 76; def u16_77(node) = @c += 77; def u16_78(node) = @c += 78; def u16_79(node) = @c += 79
  def u16_80(node) = @c += 80; def u16_81(node) = @c += 81; def u16_82(node) = @c += 82; def u16_83(node) = @c += 83; def u16_84(node) = @c += 84; def u16_85(node) = @c += 85; def u16_86(node) = @c += 86; def u16_87(node) = @c += 87
  def u16_88(node) = @c += 88; def u16_89(node) = @c += 89; def u16_90(node) = @c += 90; def u16_91(node) = @c += 91; def u16_92(node) = @c += 92; def u16_93(node) = @c += 93; def u16_94(node) = @c += 94; def u16_95(node) = @c += 95
  def u16_96(node) = @c += 96; def u16_97(node) = @c += 97; def u16_98(node) = @c += 98; def u16_99(node) = @c += 99; def u16_100(node) = @c += 100; def u16_101(node) = @c += 101; def u16_102(node) = @c += 102; def u16_103(node) = @c += 103
  def u16_104(node) = @c += 104; def u16_105(node) = @c += 105; def u16_106(node) = @c += 106; def u16_107(node) = @c += 107; def u16_108(node) = @c += 108; def u16_109(node) = @c += 109
end
class DtaC17 < DtaBase
  def on_s(node) = @c += node.t.size + 17
  def u17_0(node) = @c += 0; def u17_1(node) = @c += 1; def u17_2(node) = @c += 2; def u17_3(node) = @c += 3; def u17_4(node) = @c += 4; def u17_5(node) = @c += 5; def u17_6(node) = @c += 6; def u17_7(node) = @c += 7
  def u17_8(node) = @c += 8; def u17_9(node) = @c += 9; def u17_10(node) = @c += 10; def u17_11(node) = @c += 11; def u17_12(node) = @c += 12; def u17_13(node) = @c += 13; def u17_14(node) = @c += 14; def u17_15(node) = @c += 15
  def u17_16(node) = @c += 16; def u17_17(node) = @c += 17; def u17_18(node) = @c += 18; def u17_19(node) = @c += 19; def u17_20(node) = @c += 20; def u17_21(node) = @c += 21; def u17_22(node) = @c += 22; def u17_23(node) = @c += 23
  def u17_24(node) = @c += 24; def u17_25(node) = @c += 25; def u17_26(node) = @c += 26; def u17_27(node) = @c += 27; def u17_28(node) = @c += 28; def u17_29(node) = @c += 29; def u17_30(node) = @c += 30; def u17_31(node) = @c += 31
  def u17_32(node) = @c += 32; def u17_33(node) = @c += 33; def u17_34(node) = @c += 34; def u17_35(node) = @c += 35; def u17_36(node) = @c += 36; def u17_37(node) = @c += 37; def u17_38(node) = @c += 38; def u17_39(node) = @c += 39
  def u17_40(node) = @c += 40; def u17_41(node) = @c += 41; def u17_42(node) = @c += 42; def u17_43(node) = @c += 43; def u17_44(node) = @c += 44; def u17_45(node) = @c += 45; def u17_46(node) = @c += 46; def u17_47(node) = @c += 47
  def u17_48(node) = @c += 48; def u17_49(node) = @c += 49; def u17_50(node) = @c += 50; def u17_51(node) = @c += 51; def u17_52(node) = @c += 52; def u17_53(node) = @c += 53; def u17_54(node) = @c += 54; def u17_55(node) = @c += 55
  def u17_56(node) = @c += 56; def u17_57(node) = @c += 57; def u17_58(node) = @c += 58; def u17_59(node) = @c += 59; def u17_60(node) = @c += 60; def u17_61(node) = @c += 61; def u17_62(node) = @c += 62; def u17_63(node) = @c += 63
  def u17_64(node) = @c += 64; def u17_65(node) = @c += 65; def u17_66(node) = @c += 66; def u17_67(node) = @c += 67; def u17_68(node) = @c += 68; def u17_69(node) = @c += 69; def u17_70(node) = @c += 70; def u17_71(node) = @c += 71
  def u17_72(node) = @c += 72; def u17_73(node) = @c += 73; def u17_74(node) = @c += 74; def u17_75(node) = @c += 75; def u17_76(node) = @c += 76; def u17_77(node) = @c += 77; def u17_78(node) = @c += 78; def u17_79(node) = @c += 79
  def u17_80(node) = @c += 80; def u17_81(node) = @c += 81; def u17_82(node) = @c += 82; def u17_83(node) = @c += 83; def u17_84(node) = @c += 84; def u17_85(node) = @c += 85; def u17_86(node) = @c += 86; def u17_87(node) = @c += 87
  def u17_88(node) = @c += 88; def u17_89(node) = @c += 89; def u17_90(node) = @c += 90; def u17_91(node) = @c += 91; def u17_92(node) = @c += 92; def u17_93(node) = @c += 93; def u17_94(node) = @c += 94; def u17_95(node) = @c += 95
  def u17_96(node) = @c += 96; def u17_97(node) = @c += 97; def u17_98(node) = @c += 98; def u17_99(node) = @c += 99; def u17_100(node) = @c += 100; def u17_101(node) = @c += 101; def u17_102(node) = @c += 102; def u17_103(node) = @c += 103
  def u17_104(node) = @c += 104; def u17_105(node) = @c += 105; def u17_106(node) = @c += 106; def u17_107(node) = @c += 107; def u17_108(node) = @c += 108; def u17_109(node) = @c += 109
end
class DtaC18 < DtaBase
  def on_s(node) = @c += node.t.size + 18
  def u18_0(node) = @c += 0; def u18_1(node) = @c += 1; def u18_2(node) = @c += 2; def u18_3(node) = @c += 3; def u18_4(node) = @c += 4; def u18_5(node) = @c += 5; def u18_6(node) = @c += 6; def u18_7(node) = @c += 7
  def u18_8(node) = @c += 8; def u18_9(node) = @c += 9; def u18_10(node) = @c += 10; def u18_11(node) = @c += 11; def u18_12(node) = @c += 12; def u18_13(node) = @c += 13; def u18_14(node) = @c += 14; def u18_15(node) = @c += 15
  def u18_16(node) = @c += 16; def u18_17(node) = @c += 17; def u18_18(node) = @c += 18; def u18_19(node) = @c += 19; def u18_20(node) = @c += 20; def u18_21(node) = @c += 21; def u18_22(node) = @c += 22; def u18_23(node) = @c += 23
  def u18_24(node) = @c += 24; def u18_25(node) = @c += 25; def u18_26(node) = @c += 26; def u18_27(node) = @c += 27; def u18_28(node) = @c += 28; def u18_29(node) = @c += 29; def u18_30(node) = @c += 30; def u18_31(node) = @c += 31
  def u18_32(node) = @c += 32; def u18_33(node) = @c += 33; def u18_34(node) = @c += 34; def u18_35(node) = @c += 35; def u18_36(node) = @c += 36; def u18_37(node) = @c += 37; def u18_38(node) = @c += 38; def u18_39(node) = @c += 39
  def u18_40(node) = @c += 40; def u18_41(node) = @c += 41; def u18_42(node) = @c += 42; def u18_43(node) = @c += 43; def u18_44(node) = @c += 44; def u18_45(node) = @c += 45; def u18_46(node) = @c += 46; def u18_47(node) = @c += 47
  def u18_48(node) = @c += 48; def u18_49(node) = @c += 49; def u18_50(node) = @c += 50; def u18_51(node) = @c += 51; def u18_52(node) = @c += 52; def u18_53(node) = @c += 53; def u18_54(node) = @c += 54; def u18_55(node) = @c += 55
  def u18_56(node) = @c += 56; def u18_57(node) = @c += 57; def u18_58(node) = @c += 58; def u18_59(node) = @c += 59; def u18_60(node) = @c += 60; def u18_61(node) = @c += 61; def u18_62(node) = @c += 62; def u18_63(node) = @c += 63
  def u18_64(node) = @c += 64; def u18_65(node) = @c += 65; def u18_66(node) = @c += 66; def u18_67(node) = @c += 67; def u18_68(node) = @c += 68; def u18_69(node) = @c += 69; def u18_70(node) = @c += 70; def u18_71(node) = @c += 71
  def u18_72(node) = @c += 72; def u18_73(node) = @c += 73; def u18_74(node) = @c += 74; def u18_75(node) = @c += 75; def u18_76(node) = @c += 76; def u18_77(node) = @c += 77; def u18_78(node) = @c += 78; def u18_79(node) = @c += 79
  def u18_80(node) = @c += 80; def u18_81(node) = @c += 81; def u18_82(node) = @c += 82; def u18_83(node) = @c += 83; def u18_84(node) = @c += 84; def u18_85(node) = @c += 85; def u18_86(node) = @c += 86; def u18_87(node) = @c += 87
  def u18_88(node) = @c += 88; def u18_89(node) = @c += 89; def u18_90(node) = @c += 90; def u18_91(node) = @c += 91; def u18_92(node) = @c += 92; def u18_93(node) = @c += 93; def u18_94(node) = @c += 94; def u18_95(node) = @c += 95
  def u18_96(node) = @c += 96; def u18_97(node) = @c += 97; def u18_98(node) = @c += 98; def u18_99(node) = @c += 99; def u18_100(node) = @c += 100; def u18_101(node) = @c += 101; def u18_102(node) = @c += 102; def u18_103(node) = @c += 103
  def u18_104(node) = @c += 104; def u18_105(node) = @c += 105; def u18_106(node) = @c += 106; def u18_107(node) = @c += 107; def u18_108(node) = @c += 108; def u18_109(node) = @c += 109
end
class DtaC19 < DtaBase
  def on_s(node) = @c += node.t.size + 19
  def u19_0(node) = @c += 0; def u19_1(node) = @c += 1; def u19_2(node) = @c += 2; def u19_3(node) = @c += 3; def u19_4(node) = @c += 4; def u19_5(node) = @c += 5; def u19_6(node) = @c += 6; def u19_7(node) = @c += 7
  def u19_8(node) = @c += 8; def u19_9(node) = @c += 9; def u19_10(node) = @c += 10; def u19_11(node) = @c += 11; def u19_12(node) = @c += 12; def u19_13(node) = @c += 13; def u19_14(node) = @c += 14; def u19_15(node) = @c += 15
  def u19_16(node) = @c += 16; def u19_17(node) = @c += 17; def u19_18(node) = @c += 18; def u19_19(node) = @c += 19; def u19_20(node) = @c += 20; def u19_21(node) = @c += 21; def u19_22(node) = @c += 22; def u19_23(node) = @c += 23
  def u19_24(node) = @c += 24; def u19_25(node) = @c += 25; def u19_26(node) = @c += 26; def u19_27(node) = @c += 27; def u19_28(node) = @c += 28; def u19_29(node) = @c += 29; def u19_30(node) = @c += 30; def u19_31(node) = @c += 31
  def u19_32(node) = @c += 32; def u19_33(node) = @c += 33; def u19_34(node) = @c += 34; def u19_35(node) = @c += 35; def u19_36(node) = @c += 36; def u19_37(node) = @c += 37; def u19_38(node) = @c += 38; def u19_39(node) = @c += 39
  def u19_40(node) = @c += 40; def u19_41(node) = @c += 41; def u19_42(node) = @c += 42; def u19_43(node) = @c += 43; def u19_44(node) = @c += 44; def u19_45(node) = @c += 45; def u19_46(node) = @c += 46; def u19_47(node) = @c += 47
  def u19_48(node) = @c += 48; def u19_49(node) = @c += 49; def u19_50(node) = @c += 50; def u19_51(node) = @c += 51; def u19_52(node) = @c += 52; def u19_53(node) = @c += 53; def u19_54(node) = @c += 54; def u19_55(node) = @c += 55
  def u19_56(node) = @c += 56; def u19_57(node) = @c += 57; def u19_58(node) = @c += 58; def u19_59(node) = @c += 59; def u19_60(node) = @c += 60; def u19_61(node) = @c += 61; def u19_62(node) = @c += 62; def u19_63(node) = @c += 63
  def u19_64(node) = @c += 64; def u19_65(node) = @c += 65; def u19_66(node) = @c += 66; def u19_67(node) = @c += 67; def u19_68(node) = @c += 68; def u19_69(node) = @c += 69; def u19_70(node) = @c += 70; def u19_71(node) = @c += 71
  def u19_72(node) = @c += 72; def u19_73(node) = @c += 73; def u19_74(node) = @c += 74; def u19_75(node) = @c += 75; def u19_76(node) = @c += 76; def u19_77(node) = @c += 77; def u19_78(node) = @c += 78; def u19_79(node) = @c += 79
  def u19_80(node) = @c += 80; def u19_81(node) = @c += 81; def u19_82(node) = @c += 82; def u19_83(node) = @c += 83; def u19_84(node) = @c += 84; def u19_85(node) = @c += 85; def u19_86(node) = @c += 86; def u19_87(node) = @c += 87
  def u19_88(node) = @c += 88; def u19_89(node) = @c += 89; def u19_90(node) = @c += 90; def u19_91(node) = @c += 91; def u19_92(node) = @c += 92; def u19_93(node) = @c += 93; def u19_94(node) = @c += 94; def u19_95(node) = @c += 95
  def u19_96(node) = @c += 96; def u19_97(node) = @c += 97; def u19_98(node) = @c += 98; def u19_99(node) = @c += 99; def u19_100(node) = @c += 100; def u19_101(node) = @c += 101; def u19_102(node) = @c += 102; def u19_103(node) = @c += 103
  def u19_104(node) = @c += 104; def u19_105(node) = @c += 105; def u19_106(node) = @c += 106; def u19_107(node) = @c += 107; def u19_108(node) = @c += 108; def u19_109(node) = @c += 109
end
class DtaC20 < DtaBase
  def on_s(node) = @c += node.t.size + 20
  def u20_0(node) = @c += 0; def u20_1(node) = @c += 1; def u20_2(node) = @c += 2; def u20_3(node) = @c += 3; def u20_4(node) = @c += 4; def u20_5(node) = @c += 5; def u20_6(node) = @c += 6; def u20_7(node) = @c += 7
  def u20_8(node) = @c += 8; def u20_9(node) = @c += 9; def u20_10(node) = @c += 10; def u20_11(node) = @c += 11; def u20_12(node) = @c += 12; def u20_13(node) = @c += 13; def u20_14(node) = @c += 14; def u20_15(node) = @c += 15
  def u20_16(node) = @c += 16; def u20_17(node) = @c += 17; def u20_18(node) = @c += 18; def u20_19(node) = @c += 19; def u20_20(node) = @c += 20; def u20_21(node) = @c += 21; def u20_22(node) = @c += 22; def u20_23(node) = @c += 23
  def u20_24(node) = @c += 24; def u20_25(node) = @c += 25; def u20_26(node) = @c += 26; def u20_27(node) = @c += 27; def u20_28(node) = @c += 28; def u20_29(node) = @c += 29; def u20_30(node) = @c += 30; def u20_31(node) = @c += 31
  def u20_32(node) = @c += 32; def u20_33(node) = @c += 33; def u20_34(node) = @c += 34; def u20_35(node) = @c += 35; def u20_36(node) = @c += 36; def u20_37(node) = @c += 37; def u20_38(node) = @c += 38; def u20_39(node) = @c += 39
  def u20_40(node) = @c += 40; def u20_41(node) = @c += 41; def u20_42(node) = @c += 42; def u20_43(node) = @c += 43; def u20_44(node) = @c += 44; def u20_45(node) = @c += 45; def u20_46(node) = @c += 46; def u20_47(node) = @c += 47
  def u20_48(node) = @c += 48; def u20_49(node) = @c += 49; def u20_50(node) = @c += 50; def u20_51(node) = @c += 51; def u20_52(node) = @c += 52; def u20_53(node) = @c += 53; def u20_54(node) = @c += 54; def u20_55(node) = @c += 55
  def u20_56(node) = @c += 56; def u20_57(node) = @c += 57; def u20_58(node) = @c += 58; def u20_59(node) = @c += 59; def u20_60(node) = @c += 60; def u20_61(node) = @c += 61; def u20_62(node) = @c += 62; def u20_63(node) = @c += 63
  def u20_64(node) = @c += 64; def u20_65(node) = @c += 65; def u20_66(node) = @c += 66; def u20_67(node) = @c += 67; def u20_68(node) = @c += 68; def u20_69(node) = @c += 69; def u20_70(node) = @c += 70; def u20_71(node) = @c += 71
  def u20_72(node) = @c += 72; def u20_73(node) = @c += 73; def u20_74(node) = @c += 74; def u20_75(node) = @c += 75; def u20_76(node) = @c += 76; def u20_77(node) = @c += 77; def u20_78(node) = @c += 78; def u20_79(node) = @c += 79
  def u20_80(node) = @c += 80; def u20_81(node) = @c += 81; def u20_82(node) = @c += 82; def u20_83(node) = @c += 83; def u20_84(node) = @c += 84; def u20_85(node) = @c += 85; def u20_86(node) = @c += 86; def u20_87(node) = @c += 87
  def u20_88(node) = @c += 88; def u20_89(node) = @c += 89; def u20_90(node) = @c += 90; def u20_91(node) = @c += 91; def u20_92(node) = @c += 92; def u20_93(node) = @c += 93; def u20_94(node) = @c += 94; def u20_95(node) = @c += 95
  def u20_96(node) = @c += 96; def u20_97(node) = @c += 97; def u20_98(node) = @c += 98; def u20_99(node) = @c += 99; def u20_100(node) = @c += 100; def u20_101(node) = @c += 101; def u20_102(node) = @c += 102; def u20_103(node) = @c += 103
  def u20_104(node) = @c += 104; def u20_105(node) = @c += 105; def u20_106(node) = @c += 106; def u20_107(node) = @c += 107; def u20_108(node) = @c += 108; def u20_109(node) = @c += 109
end
class DtaC21 < DtaBase
  def on_s(node) = @c += node.t.size + 21
  def on_any(node, k = 3) = super + 1
  def u21_0(node) = @c += 0; def u21_1(node) = @c += 1; def u21_2(node) = @c += 2; def u21_3(node) = @c += 3; def u21_4(node) = @c += 4; def u21_5(node) = @c += 5; def u21_6(node) = @c += 6; def u21_7(node) = @c += 7
  def u21_8(node) = @c += 8; def u21_9(node) = @c += 9; def u21_10(node) = @c += 10; def u21_11(node) = @c += 11; def u21_12(node) = @c += 12; def u21_13(node) = @c += 13; def u21_14(node) = @c += 14; def u21_15(node) = @c += 15
  def u21_16(node) = @c += 16; def u21_17(node) = @c += 17; def u21_18(node) = @c += 18; def u21_19(node) = @c += 19; def u21_20(node) = @c += 20; def u21_21(node) = @c += 21; def u21_22(node) = @c += 22; def u21_23(node) = @c += 23
  def u21_24(node) = @c += 24; def u21_25(node) = @c += 25; def u21_26(node) = @c += 26; def u21_27(node) = @c += 27; def u21_28(node) = @c += 28; def u21_29(node) = @c += 29; def u21_30(node) = @c += 30; def u21_31(node) = @c += 31
  def u21_32(node) = @c += 32; def u21_33(node) = @c += 33; def u21_34(node) = @c += 34; def u21_35(node) = @c += 35; def u21_36(node) = @c += 36; def u21_37(node) = @c += 37; def u21_38(node) = @c += 38; def u21_39(node) = @c += 39
  def u21_40(node) = @c += 40; def u21_41(node) = @c += 41; def u21_42(node) = @c += 42; def u21_43(node) = @c += 43; def u21_44(node) = @c += 44; def u21_45(node) = @c += 45; def u21_46(node) = @c += 46; def u21_47(node) = @c += 47
  def u21_48(node) = @c += 48; def u21_49(node) = @c += 49; def u21_50(node) = @c += 50; def u21_51(node) = @c += 51; def u21_52(node) = @c += 52; def u21_53(node) = @c += 53; def u21_54(node) = @c += 54; def u21_55(node) = @c += 55
  def u21_56(node) = @c += 56; def u21_57(node) = @c += 57; def u21_58(node) = @c += 58; def u21_59(node) = @c += 59; def u21_60(node) = @c += 60; def u21_61(node) = @c += 61; def u21_62(node) = @c += 62; def u21_63(node) = @c += 63
  def u21_64(node) = @c += 64; def u21_65(node) = @c += 65; def u21_66(node) = @c += 66; def u21_67(node) = @c += 67; def u21_68(node) = @c += 68; def u21_69(node) = @c += 69; def u21_70(node) = @c += 70; def u21_71(node) = @c += 71
  def u21_72(node) = @c += 72; def u21_73(node) = @c += 73; def u21_74(node) = @c += 74; def u21_75(node) = @c += 75; def u21_76(node) = @c += 76; def u21_77(node) = @c += 77; def u21_78(node) = @c += 78; def u21_79(node) = @c += 79
  def u21_80(node) = @c += 80; def u21_81(node) = @c += 81; def u21_82(node) = @c += 82; def u21_83(node) = @c += 83; def u21_84(node) = @c += 84; def u21_85(node) = @c += 85; def u21_86(node) = @c += 86; def u21_87(node) = @c += 87
  def u21_88(node) = @c += 88; def u21_89(node) = @c += 89; def u21_90(node) = @c += 90; def u21_91(node) = @c += 91; def u21_92(node) = @c += 92; def u21_93(node) = @c += 93; def u21_94(node) = @c += 94; def u21_95(node) = @c += 95
  def u21_96(node) = @c += 96; def u21_97(node) = @c += 97; def u21_98(node) = @c += 98; def u21_99(node) = @c += 99; def u21_100(node) = @c += 100; def u21_101(node) = @c += 101; def u21_102(node) = @c += 102; def u21_103(node) = @c += 103
  def u21_104(node) = @c += 104; def u21_105(node) = @c += 105; def u21_106(node) = @c += 106; def u21_107(node) = @c += 107; def u21_108(node) = @c += 108; def u21_109(node) = @c += 109
end
class DtaC22 < DtaBase
  def on_s(node) = @c += node.t.size + 22
  def u22_0(node) = @c += 0; def u22_1(node) = @c += 1; def u22_2(node) = @c += 2; def u22_3(node) = @c += 3; def u22_4(node) = @c += 4; def u22_5(node) = @c += 5; def u22_6(node) = @c += 6; def u22_7(node) = @c += 7
  def u22_8(node) = @c += 8; def u22_9(node) = @c += 9; def u22_10(node) = @c += 10; def u22_11(node) = @c += 11; def u22_12(node) = @c += 12; def u22_13(node) = @c += 13; def u22_14(node) = @c += 14; def u22_15(node) = @c += 15
  def u22_16(node) = @c += 16; def u22_17(node) = @c += 17; def u22_18(node) = @c += 18; def u22_19(node) = @c += 19; def u22_20(node) = @c += 20; def u22_21(node) = @c += 21; def u22_22(node) = @c += 22; def u22_23(node) = @c += 23
  def u22_24(node) = @c += 24; def u22_25(node) = @c += 25; def u22_26(node) = @c += 26; def u22_27(node) = @c += 27; def u22_28(node) = @c += 28; def u22_29(node) = @c += 29; def u22_30(node) = @c += 30; def u22_31(node) = @c += 31
  def u22_32(node) = @c += 32; def u22_33(node) = @c += 33; def u22_34(node) = @c += 34; def u22_35(node) = @c += 35; def u22_36(node) = @c += 36; def u22_37(node) = @c += 37; def u22_38(node) = @c += 38; def u22_39(node) = @c += 39
  def u22_40(node) = @c += 40; def u22_41(node) = @c += 41; def u22_42(node) = @c += 42; def u22_43(node) = @c += 43; def u22_44(node) = @c += 44; def u22_45(node) = @c += 45; def u22_46(node) = @c += 46; def u22_47(node) = @c += 47
  def u22_48(node) = @c += 48; def u22_49(node) = @c += 49; def u22_50(node) = @c += 50; def u22_51(node) = @c += 51; def u22_52(node) = @c += 52; def u22_53(node) = @c += 53; def u22_54(node) = @c += 54; def u22_55(node) = @c += 55
  def u22_56(node) = @c += 56; def u22_57(node) = @c += 57; def u22_58(node) = @c += 58; def u22_59(node) = @c += 59; def u22_60(node) = @c += 60; def u22_61(node) = @c += 61; def u22_62(node) = @c += 62; def u22_63(node) = @c += 63
  def u22_64(node) = @c += 64; def u22_65(node) = @c += 65; def u22_66(node) = @c += 66; def u22_67(node) = @c += 67; def u22_68(node) = @c += 68; def u22_69(node) = @c += 69; def u22_70(node) = @c += 70; def u22_71(node) = @c += 71
  def u22_72(node) = @c += 72; def u22_73(node) = @c += 73; def u22_74(node) = @c += 74; def u22_75(node) = @c += 75; def u22_76(node) = @c += 76; def u22_77(node) = @c += 77; def u22_78(node) = @c += 78; def u22_79(node) = @c += 79
  def u22_80(node) = @c += 80; def u22_81(node) = @c += 81; def u22_82(node) = @c += 82; def u22_83(node) = @c += 83; def u22_84(node) = @c += 84; def u22_85(node) = @c += 85; def u22_86(node) = @c += 86; def u22_87(node) = @c += 87
  def u22_88(node) = @c += 88; def u22_89(node) = @c += 89; def u22_90(node) = @c += 90; def u22_91(node) = @c += 91; def u22_92(node) = @c += 92; def u22_93(node) = @c += 93; def u22_94(node) = @c += 94; def u22_95(node) = @c += 95
  def u22_96(node) = @c += 96; def u22_97(node) = @c += 97; def u22_98(node) = @c += 98; def u22_99(node) = @c += 99; def u22_100(node) = @c += 100; def u22_101(node) = @c += 101; def u22_102(node) = @c += 102; def u22_103(node) = @c += 103
  def u22_104(node) = @c += 104; def u22_105(node) = @c += 105; def u22_106(node) = @c += 106; def u22_107(node) = @c += 107; def u22_108(node) = @c += 108; def u22_109(node) = @c += 109
end
class DtaC23 < DtaBase
  def on_s(node) = @c += node.t.size + 23
  def u23_0(node) = @c += 0; def u23_1(node) = @c += 1; def u23_2(node) = @c += 2; def u23_3(node) = @c += 3; def u23_4(node) = @c += 4; def u23_5(node) = @c += 5; def u23_6(node) = @c += 6; def u23_7(node) = @c += 7
  def u23_8(node) = @c += 8; def u23_9(node) = @c += 9; def u23_10(node) = @c += 10; def u23_11(node) = @c += 11; def u23_12(node) = @c += 12; def u23_13(node) = @c += 13; def u23_14(node) = @c += 14; def u23_15(node) = @c += 15
  def u23_16(node) = @c += 16; def u23_17(node) = @c += 17; def u23_18(node) = @c += 18; def u23_19(node) = @c += 19; def u23_20(node) = @c += 20; def u23_21(node) = @c += 21; def u23_22(node) = @c += 22; def u23_23(node) = @c += 23
  def u23_24(node) = @c += 24; def u23_25(node) = @c += 25; def u23_26(node) = @c += 26; def u23_27(node) = @c += 27; def u23_28(node) = @c += 28; def u23_29(node) = @c += 29; def u23_30(node) = @c += 30; def u23_31(node) = @c += 31
  def u23_32(node) = @c += 32; def u23_33(node) = @c += 33; def u23_34(node) = @c += 34; def u23_35(node) = @c += 35; def u23_36(node) = @c += 36; def u23_37(node) = @c += 37; def u23_38(node) = @c += 38; def u23_39(node) = @c += 39
  def u23_40(node) = @c += 40; def u23_41(node) = @c += 41; def u23_42(node) = @c += 42; def u23_43(node) = @c += 43; def u23_44(node) = @c += 44; def u23_45(node) = @c += 45; def u23_46(node) = @c += 46; def u23_47(node) = @c += 47
  def u23_48(node) = @c += 48; def u23_49(node) = @c += 49; def u23_50(node) = @c += 50; def u23_51(node) = @c += 51; def u23_52(node) = @c += 52; def u23_53(node) = @c += 53; def u23_54(node) = @c += 54; def u23_55(node) = @c += 55
  def u23_56(node) = @c += 56; def u23_57(node) = @c += 57; def u23_58(node) = @c += 58; def u23_59(node) = @c += 59; def u23_60(node) = @c += 60; def u23_61(node) = @c += 61; def u23_62(node) = @c += 62; def u23_63(node) = @c += 63
  def u23_64(node) = @c += 64; def u23_65(node) = @c += 65; def u23_66(node) = @c += 66; def u23_67(node) = @c += 67; def u23_68(node) = @c += 68; def u23_69(node) = @c += 69; def u23_70(node) = @c += 70; def u23_71(node) = @c += 71
  def u23_72(node) = @c += 72; def u23_73(node) = @c += 73; def u23_74(node) = @c += 74; def u23_75(node) = @c += 75; def u23_76(node) = @c += 76; def u23_77(node) = @c += 77; def u23_78(node) = @c += 78; def u23_79(node) = @c += 79
  def u23_80(node) = @c += 80; def u23_81(node) = @c += 81; def u23_82(node) = @c += 82; def u23_83(node) = @c += 83; def u23_84(node) = @c += 84; def u23_85(node) = @c += 85; def u23_86(node) = @c += 86; def u23_87(node) = @c += 87
  def u23_88(node) = @c += 88; def u23_89(node) = @c += 89; def u23_90(node) = @c += 90; def u23_91(node) = @c += 91; def u23_92(node) = @c += 92; def u23_93(node) = @c += 93; def u23_94(node) = @c += 94; def u23_95(node) = @c += 95
  def u23_96(node) = @c += 96; def u23_97(node) = @c += 97; def u23_98(node) = @c += 98; def u23_99(node) = @c += 99; def u23_100(node) = @c += 100; def u23_101(node) = @c += 101; def u23_102(node) = @c += 102; def u23_103(node) = @c += 103
  def u23_104(node) = @c += 104; def u23_105(node) = @c += 105; def u23_106(node) = @c += 106; def u23_107(node) = @c += 107; def u23_108(node) = @c += 108; def u23_109(node) = @c += 109
end
class DtaC24 < DtaBase
  def on_s(node) = @c += node.t.size + 24
  def u24_0(node) = @c += 0; def u24_1(node) = @c += 1; def u24_2(node) = @c += 2; def u24_3(node) = @c += 3; def u24_4(node) = @c += 4; def u24_5(node) = @c += 5; def u24_6(node) = @c += 6; def u24_7(node) = @c += 7
  def u24_8(node) = @c += 8; def u24_9(node) = @c += 9; def u24_10(node) = @c += 10; def u24_11(node) = @c += 11; def u24_12(node) = @c += 12; def u24_13(node) = @c += 13; def u24_14(node) = @c += 14; def u24_15(node) = @c += 15
  def u24_16(node) = @c += 16; def u24_17(node) = @c += 17; def u24_18(node) = @c += 18; def u24_19(node) = @c += 19; def u24_20(node) = @c += 20; def u24_21(node) = @c += 21; def u24_22(node) = @c += 22; def u24_23(node) = @c += 23
  def u24_24(node) = @c += 24; def u24_25(node) = @c += 25; def u24_26(node) = @c += 26; def u24_27(node) = @c += 27; def u24_28(node) = @c += 28; def u24_29(node) = @c += 29; def u24_30(node) = @c += 30; def u24_31(node) = @c += 31
  def u24_32(node) = @c += 32; def u24_33(node) = @c += 33; def u24_34(node) = @c += 34; def u24_35(node) = @c += 35; def u24_36(node) = @c += 36; def u24_37(node) = @c += 37; def u24_38(node) = @c += 38; def u24_39(node) = @c += 39
  def u24_40(node) = @c += 40; def u24_41(node) = @c += 41; def u24_42(node) = @c += 42; def u24_43(node) = @c += 43; def u24_44(node) = @c += 44; def u24_45(node) = @c += 45; def u24_46(node) = @c += 46; def u24_47(node) = @c += 47
  def u24_48(node) = @c += 48; def u24_49(node) = @c += 49; def u24_50(node) = @c += 50; def u24_51(node) = @c += 51; def u24_52(node) = @c += 52; def u24_53(node) = @c += 53; def u24_54(node) = @c += 54; def u24_55(node) = @c += 55
  def u24_56(node) = @c += 56; def u24_57(node) = @c += 57; def u24_58(node) = @c += 58; def u24_59(node) = @c += 59; def u24_60(node) = @c += 60; def u24_61(node) = @c += 61; def u24_62(node) = @c += 62; def u24_63(node) = @c += 63
  def u24_64(node) = @c += 64; def u24_65(node) = @c += 65; def u24_66(node) = @c += 66; def u24_67(node) = @c += 67; def u24_68(node) = @c += 68; def u24_69(node) = @c += 69; def u24_70(node) = @c += 70; def u24_71(node) = @c += 71
  def u24_72(node) = @c += 72; def u24_73(node) = @c += 73; def u24_74(node) = @c += 74; def u24_75(node) = @c += 75; def u24_76(node) = @c += 76; def u24_77(node) = @c += 77; def u24_78(node) = @c += 78; def u24_79(node) = @c += 79
  def u24_80(node) = @c += 80; def u24_81(node) = @c += 81; def u24_82(node) = @c += 82; def u24_83(node) = @c += 83; def u24_84(node) = @c += 84; def u24_85(node) = @c += 85; def u24_86(node) = @c += 86; def u24_87(node) = @c += 87
  def u24_88(node) = @c += 88; def u24_89(node) = @c += 89; def u24_90(node) = @c += 90; def u24_91(node) = @c += 91; def u24_92(node) = @c += 92; def u24_93(node) = @c += 93; def u24_94(node) = @c += 94; def u24_95(node) = @c += 95
  def u24_96(node) = @c += 96; def u24_97(node) = @c += 97; def u24_98(node) = @c += 98; def u24_99(node) = @c += 99; def u24_100(node) = @c += 100; def u24_101(node) = @c += 101; def u24_102(node) = @c += 102; def u24_103(node) = @c += 103
  def u24_104(node) = @c += 104; def u24_105(node) = @c += 105; def u24_106(node) = @c += 106; def u24_107(node) = @c += 107; def u24_108(node) = @c += 108; def u24_109(node) = @c += 109
end
class DtaC25 < DtaBase
  def on_s(node) = @c += node.t.size + 25
  def u25_0(node) = @c += 0; def u25_1(node) = @c += 1; def u25_2(node) = @c += 2; def u25_3(node) = @c += 3; def u25_4(node) = @c += 4; def u25_5(node) = @c += 5; def u25_6(node) = @c += 6; def u25_7(node) = @c += 7
  def u25_8(node) = @c += 8; def u25_9(node) = @c += 9; def u25_10(node) = @c += 10; def u25_11(node) = @c += 11; def u25_12(node) = @c += 12; def u25_13(node) = @c += 13; def u25_14(node) = @c += 14; def u25_15(node) = @c += 15
  def u25_16(node) = @c += 16; def u25_17(node) = @c += 17; def u25_18(node) = @c += 18; def u25_19(node) = @c += 19; def u25_20(node) = @c += 20; def u25_21(node) = @c += 21; def u25_22(node) = @c += 22; def u25_23(node) = @c += 23
  def u25_24(node) = @c += 24; def u25_25(node) = @c += 25; def u25_26(node) = @c += 26; def u25_27(node) = @c += 27; def u25_28(node) = @c += 28; def u25_29(node) = @c += 29; def u25_30(node) = @c += 30; def u25_31(node) = @c += 31
  def u25_32(node) = @c += 32; def u25_33(node) = @c += 33; def u25_34(node) = @c += 34; def u25_35(node) = @c += 35; def u25_36(node) = @c += 36; def u25_37(node) = @c += 37; def u25_38(node) = @c += 38; def u25_39(node) = @c += 39
  def u25_40(node) = @c += 40; def u25_41(node) = @c += 41; def u25_42(node) = @c += 42; def u25_43(node) = @c += 43; def u25_44(node) = @c += 44; def u25_45(node) = @c += 45; def u25_46(node) = @c += 46; def u25_47(node) = @c += 47
  def u25_48(node) = @c += 48; def u25_49(node) = @c += 49; def u25_50(node) = @c += 50; def u25_51(node) = @c += 51; def u25_52(node) = @c += 52; def u25_53(node) = @c += 53; def u25_54(node) = @c += 54; def u25_55(node) = @c += 55
  def u25_56(node) = @c += 56; def u25_57(node) = @c += 57; def u25_58(node) = @c += 58; def u25_59(node) = @c += 59; def u25_60(node) = @c += 60; def u25_61(node) = @c += 61; def u25_62(node) = @c += 62; def u25_63(node) = @c += 63
  def u25_64(node) = @c += 64; def u25_65(node) = @c += 65; def u25_66(node) = @c += 66; def u25_67(node) = @c += 67; def u25_68(node) = @c += 68; def u25_69(node) = @c += 69; def u25_70(node) = @c += 70; def u25_71(node) = @c += 71
  def u25_72(node) = @c += 72; def u25_73(node) = @c += 73; def u25_74(node) = @c += 74; def u25_75(node) = @c += 75; def u25_76(node) = @c += 76; def u25_77(node) = @c += 77; def u25_78(node) = @c += 78; def u25_79(node) = @c += 79
  def u25_80(node) = @c += 80; def u25_81(node) = @c += 81; def u25_82(node) = @c += 82; def u25_83(node) = @c += 83; def u25_84(node) = @c += 84; def u25_85(node) = @c += 85; def u25_86(node) = @c += 86; def u25_87(node) = @c += 87
  def u25_88(node) = @c += 88; def u25_89(node) = @c += 89; def u25_90(node) = @c += 90; def u25_91(node) = @c += 91; def u25_92(node) = @c += 92; def u25_93(node) = @c += 93; def u25_94(node) = @c += 94; def u25_95(node) = @c += 95
  def u25_96(node) = @c += 96; def u25_97(node) = @c += 97; def u25_98(node) = @c += 98; def u25_99(node) = @c += 99; def u25_100(node) = @c += 100; def u25_101(node) = @c += 101; def u25_102(node) = @c += 102; def u25_103(node) = @c += 103
  def u25_104(node) = @c += 104; def u25_105(node) = @c += 105; def u25_106(node) = @c += 106; def u25_107(node) = @c += 107; def u25_108(node) = @c += 108; def u25_109(node) = @c += 109
end
class DtaC26 < DtaBase
  def on_s(node) = @c += node.t.size + 26
  def u26_0(node) = @c += 0; def u26_1(node) = @c += 1; def u26_2(node) = @c += 2; def u26_3(node) = @c += 3; def u26_4(node) = @c += 4; def u26_5(node) = @c += 5; def u26_6(node) = @c += 6; def u26_7(node) = @c += 7
  def u26_8(node) = @c += 8; def u26_9(node) = @c += 9; def u26_10(node) = @c += 10; def u26_11(node) = @c += 11; def u26_12(node) = @c += 12; def u26_13(node) = @c += 13; def u26_14(node) = @c += 14; def u26_15(node) = @c += 15
  def u26_16(node) = @c += 16; def u26_17(node) = @c += 17; def u26_18(node) = @c += 18; def u26_19(node) = @c += 19; def u26_20(node) = @c += 20; def u26_21(node) = @c += 21; def u26_22(node) = @c += 22; def u26_23(node) = @c += 23
  def u26_24(node) = @c += 24; def u26_25(node) = @c += 25; def u26_26(node) = @c += 26; def u26_27(node) = @c += 27; def u26_28(node) = @c += 28; def u26_29(node) = @c += 29; def u26_30(node) = @c += 30; def u26_31(node) = @c += 31
  def u26_32(node) = @c += 32; def u26_33(node) = @c += 33; def u26_34(node) = @c += 34; def u26_35(node) = @c += 35; def u26_36(node) = @c += 36; def u26_37(node) = @c += 37; def u26_38(node) = @c += 38; def u26_39(node) = @c += 39
  def u26_40(node) = @c += 40; def u26_41(node) = @c += 41; def u26_42(node) = @c += 42; def u26_43(node) = @c += 43; def u26_44(node) = @c += 44; def u26_45(node) = @c += 45; def u26_46(node) = @c += 46; def u26_47(node) = @c += 47
  def u26_48(node) = @c += 48; def u26_49(node) = @c += 49; def u26_50(node) = @c += 50; def u26_51(node) = @c += 51; def u26_52(node) = @c += 52; def u26_53(node) = @c += 53; def u26_54(node) = @c += 54; def u26_55(node) = @c += 55
  def u26_56(node) = @c += 56; def u26_57(node) = @c += 57; def u26_58(node) = @c += 58; def u26_59(node) = @c += 59; def u26_60(node) = @c += 60; def u26_61(node) = @c += 61; def u26_62(node) = @c += 62; def u26_63(node) = @c += 63
  def u26_64(node) = @c += 64; def u26_65(node) = @c += 65; def u26_66(node) = @c += 66; def u26_67(node) = @c += 67; def u26_68(node) = @c += 68; def u26_69(node) = @c += 69; def u26_70(node) = @c += 70; def u26_71(node) = @c += 71
  def u26_72(node) = @c += 72; def u26_73(node) = @c += 73; def u26_74(node) = @c += 74; def u26_75(node) = @c += 75; def u26_76(node) = @c += 76; def u26_77(node) = @c += 77; def u26_78(node) = @c += 78; def u26_79(node) = @c += 79
  def u26_80(node) = @c += 80; def u26_81(node) = @c += 81; def u26_82(node) = @c += 82; def u26_83(node) = @c += 83; def u26_84(node) = @c += 84; def u26_85(node) = @c += 85; def u26_86(node) = @c += 86; def u26_87(node) = @c += 87
  def u26_88(node) = @c += 88; def u26_89(node) = @c += 89; def u26_90(node) = @c += 90; def u26_91(node) = @c += 91; def u26_92(node) = @c += 92; def u26_93(node) = @c += 93; def u26_94(node) = @c += 94; def u26_95(node) = @c += 95
  def u26_96(node) = @c += 96; def u26_97(node) = @c += 97; def u26_98(node) = @c += 98; def u26_99(node) = @c += 99; def u26_100(node) = @c += 100; def u26_101(node) = @c += 101; def u26_102(node) = @c += 102; def u26_103(node) = @c += 103
  def u26_104(node) = @c += 104; def u26_105(node) = @c += 105; def u26_106(node) = @c += 106; def u26_107(node) = @c += 107; def u26_108(node) = @c += 108; def u26_109(node) = @c += 109
end
class DtaC27 < DtaBase
  def on_s(node) = @c += node.t.size + 27
  def u27_0(node) = @c += 0; def u27_1(node) = @c += 1; def u27_2(node) = @c += 2; def u27_3(node) = @c += 3; def u27_4(node) = @c += 4; def u27_5(node) = @c += 5; def u27_6(node) = @c += 6; def u27_7(node) = @c += 7
  def u27_8(node) = @c += 8; def u27_9(node) = @c += 9; def u27_10(node) = @c += 10; def u27_11(node) = @c += 11; def u27_12(node) = @c += 12; def u27_13(node) = @c += 13; def u27_14(node) = @c += 14; def u27_15(node) = @c += 15
  def u27_16(node) = @c += 16; def u27_17(node) = @c += 17; def u27_18(node) = @c += 18; def u27_19(node) = @c += 19; def u27_20(node) = @c += 20; def u27_21(node) = @c += 21; def u27_22(node) = @c += 22; def u27_23(node) = @c += 23
  def u27_24(node) = @c += 24; def u27_25(node) = @c += 25; def u27_26(node) = @c += 26; def u27_27(node) = @c += 27; def u27_28(node) = @c += 28; def u27_29(node) = @c += 29; def u27_30(node) = @c += 30; def u27_31(node) = @c += 31
  def u27_32(node) = @c += 32; def u27_33(node) = @c += 33; def u27_34(node) = @c += 34; def u27_35(node) = @c += 35; def u27_36(node) = @c += 36; def u27_37(node) = @c += 37; def u27_38(node) = @c += 38; def u27_39(node) = @c += 39
  def u27_40(node) = @c += 40; def u27_41(node) = @c += 41; def u27_42(node) = @c += 42; def u27_43(node) = @c += 43; def u27_44(node) = @c += 44; def u27_45(node) = @c += 45; def u27_46(node) = @c += 46; def u27_47(node) = @c += 47
  def u27_48(node) = @c += 48; def u27_49(node) = @c += 49; def u27_50(node) = @c += 50; def u27_51(node) = @c += 51; def u27_52(node) = @c += 52; def u27_53(node) = @c += 53; def u27_54(node) = @c += 54; def u27_55(node) = @c += 55
  def u27_56(node) = @c += 56; def u27_57(node) = @c += 57; def u27_58(node) = @c += 58; def u27_59(node) = @c += 59; def u27_60(node) = @c += 60; def u27_61(node) = @c += 61; def u27_62(node) = @c += 62; def u27_63(node) = @c += 63
  def u27_64(node) = @c += 64; def u27_65(node) = @c += 65; def u27_66(node) = @c += 66; def u27_67(node) = @c += 67; def u27_68(node) = @c += 68; def u27_69(node) = @c += 69; def u27_70(node) = @c += 70; def u27_71(node) = @c += 71
  def u27_72(node) = @c += 72; def u27_73(node) = @c += 73; def u27_74(node) = @c += 74; def u27_75(node) = @c += 75; def u27_76(node) = @c += 76; def u27_77(node) = @c += 77; def u27_78(node) = @c += 78; def u27_79(node) = @c += 79
  def u27_80(node) = @c += 80; def u27_81(node) = @c += 81; def u27_82(node) = @c += 82; def u27_83(node) = @c += 83; def u27_84(node) = @c += 84; def u27_85(node) = @c += 85; def u27_86(node) = @c += 86; def u27_87(node) = @c += 87
  def u27_88(node) = @c += 88; def u27_89(node) = @c += 89; def u27_90(node) = @c += 90; def u27_91(node) = @c += 91; def u27_92(node) = @c += 92; def u27_93(node) = @c += 93; def u27_94(node) = @c += 94; def u27_95(node) = @c += 95
  def u27_96(node) = @c += 96; def u27_97(node) = @c += 97; def u27_98(node) = @c += 98; def u27_99(node) = @c += 99; def u27_100(node) = @c += 100; def u27_101(node) = @c += 101; def u27_102(node) = @c += 102; def u27_103(node) = @c += 103
  def u27_104(node) = @c += 104; def u27_105(node) = @c += 105; def u27_106(node) = @c += 106; def u27_107(node) = @c += 107; def u27_108(node) = @c += 108; def u27_109(node) = @c += 109
end
class DtaC28 < DtaBase
  def on_s(node) = @c += node.t.size + 28
  def on_any(node, k = 3) = super + 1
  def u28_0(node) = @c += 0; def u28_1(node) = @c += 1; def u28_2(node) = @c += 2; def u28_3(node) = @c += 3; def u28_4(node) = @c += 4; def u28_5(node) = @c += 5; def u28_6(node) = @c += 6; def u28_7(node) = @c += 7
  def u28_8(node) = @c += 8; def u28_9(node) = @c += 9; def u28_10(node) = @c += 10; def u28_11(node) = @c += 11; def u28_12(node) = @c += 12; def u28_13(node) = @c += 13; def u28_14(node) = @c += 14; def u28_15(node) = @c += 15
  def u28_16(node) = @c += 16; def u28_17(node) = @c += 17; def u28_18(node) = @c += 18; def u28_19(node) = @c += 19; def u28_20(node) = @c += 20; def u28_21(node) = @c += 21; def u28_22(node) = @c += 22; def u28_23(node) = @c += 23
  def u28_24(node) = @c += 24; def u28_25(node) = @c += 25; def u28_26(node) = @c += 26; def u28_27(node) = @c += 27; def u28_28(node) = @c += 28; def u28_29(node) = @c += 29; def u28_30(node) = @c += 30; def u28_31(node) = @c += 31
  def u28_32(node) = @c += 32; def u28_33(node) = @c += 33; def u28_34(node) = @c += 34; def u28_35(node) = @c += 35; def u28_36(node) = @c += 36; def u28_37(node) = @c += 37; def u28_38(node) = @c += 38; def u28_39(node) = @c += 39
  def u28_40(node) = @c += 40; def u28_41(node) = @c += 41; def u28_42(node) = @c += 42; def u28_43(node) = @c += 43; def u28_44(node) = @c += 44; def u28_45(node) = @c += 45; def u28_46(node) = @c += 46; def u28_47(node) = @c += 47
  def u28_48(node) = @c += 48; def u28_49(node) = @c += 49; def u28_50(node) = @c += 50; def u28_51(node) = @c += 51; def u28_52(node) = @c += 52; def u28_53(node) = @c += 53; def u28_54(node) = @c += 54; def u28_55(node) = @c += 55
  def u28_56(node) = @c += 56; def u28_57(node) = @c += 57; def u28_58(node) = @c += 58; def u28_59(node) = @c += 59; def u28_60(node) = @c += 60; def u28_61(node) = @c += 61; def u28_62(node) = @c += 62; def u28_63(node) = @c += 63
  def u28_64(node) = @c += 64; def u28_65(node) = @c += 65; def u28_66(node) = @c += 66; def u28_67(node) = @c += 67; def u28_68(node) = @c += 68; def u28_69(node) = @c += 69; def u28_70(node) = @c += 70; def u28_71(node) = @c += 71
  def u28_72(node) = @c += 72; def u28_73(node) = @c += 73; def u28_74(node) = @c += 74; def u28_75(node) = @c += 75; def u28_76(node) = @c += 76; def u28_77(node) = @c += 77; def u28_78(node) = @c += 78; def u28_79(node) = @c += 79
  def u28_80(node) = @c += 80; def u28_81(node) = @c += 81; def u28_82(node) = @c += 82; def u28_83(node) = @c += 83; def u28_84(node) = @c += 84; def u28_85(node) = @c += 85; def u28_86(node) = @c += 86; def u28_87(node) = @c += 87
  def u28_88(node) = @c += 88; def u28_89(node) = @c += 89; def u28_90(node) = @c += 90; def u28_91(node) = @c += 91; def u28_92(node) = @c += 92; def u28_93(node) = @c += 93; def u28_94(node) = @c += 94; def u28_95(node) = @c += 95
  def u28_96(node) = @c += 96; def u28_97(node) = @c += 97; def u28_98(node) = @c += 98; def u28_99(node) = @c += 99; def u28_100(node) = @c += 100; def u28_101(node) = @c += 101; def u28_102(node) = @c += 102; def u28_103(node) = @c += 103
  def u28_104(node) = @c += 104; def u28_105(node) = @c += 105; def u28_106(node) = @c += 106; def u28_107(node) = @c += 107; def u28_108(node) = @c += 108; def u28_109(node) = @c += 109
end
class DtaC29 < DtaBase
  def on_s(node) = @c += node.t.size + 29
  def u29_0(node) = @c += 0; def u29_1(node) = @c += 1; def u29_2(node) = @c += 2; def u29_3(node) = @c += 3; def u29_4(node) = @c += 4; def u29_5(node) = @c += 5; def u29_6(node) = @c += 6; def u29_7(node) = @c += 7
  def u29_8(node) = @c += 8; def u29_9(node) = @c += 9; def u29_10(node) = @c += 10; def u29_11(node) = @c += 11; def u29_12(node) = @c += 12; def u29_13(node) = @c += 13; def u29_14(node) = @c += 14; def u29_15(node) = @c += 15
  def u29_16(node) = @c += 16; def u29_17(node) = @c += 17; def u29_18(node) = @c += 18; def u29_19(node) = @c += 19; def u29_20(node) = @c += 20; def u29_21(node) = @c += 21; def u29_22(node) = @c += 22; def u29_23(node) = @c += 23
  def u29_24(node) = @c += 24; def u29_25(node) = @c += 25; def u29_26(node) = @c += 26; def u29_27(node) = @c += 27; def u29_28(node) = @c += 28; def u29_29(node) = @c += 29; def u29_30(node) = @c += 30; def u29_31(node) = @c += 31
  def u29_32(node) = @c += 32; def u29_33(node) = @c += 33; def u29_34(node) = @c += 34; def u29_35(node) = @c += 35; def u29_36(node) = @c += 36; def u29_37(node) = @c += 37; def u29_38(node) = @c += 38; def u29_39(node) = @c += 39
  def u29_40(node) = @c += 40; def u29_41(node) = @c += 41; def u29_42(node) = @c += 42; def u29_43(node) = @c += 43; def u29_44(node) = @c += 44; def u29_45(node) = @c += 45; def u29_46(node) = @c += 46; def u29_47(node) = @c += 47
  def u29_48(node) = @c += 48; def u29_49(node) = @c += 49; def u29_50(node) = @c += 50; def u29_51(node) = @c += 51; def u29_52(node) = @c += 52; def u29_53(node) = @c += 53; def u29_54(node) = @c += 54; def u29_55(node) = @c += 55
  def u29_56(node) = @c += 56; def u29_57(node) = @c += 57; def u29_58(node) = @c += 58; def u29_59(node) = @c += 59; def u29_60(node) = @c += 60; def u29_61(node) = @c += 61; def u29_62(node) = @c += 62; def u29_63(node) = @c += 63
  def u29_64(node) = @c += 64; def u29_65(node) = @c += 65; def u29_66(node) = @c += 66; def u29_67(node) = @c += 67; def u29_68(node) = @c += 68; def u29_69(node) = @c += 69; def u29_70(node) = @c += 70; def u29_71(node) = @c += 71
  def u29_72(node) = @c += 72; def u29_73(node) = @c += 73; def u29_74(node) = @c += 74; def u29_75(node) = @c += 75; def u29_76(node) = @c += 76; def u29_77(node) = @c += 77; def u29_78(node) = @c += 78; def u29_79(node) = @c += 79
  def u29_80(node) = @c += 80; def u29_81(node) = @c += 81; def u29_82(node) = @c += 82; def u29_83(node) = @c += 83; def u29_84(node) = @c += 84; def u29_85(node) = @c += 85; def u29_86(node) = @c += 86; def u29_87(node) = @c += 87
  def u29_88(node) = @c += 88; def u29_89(node) = @c += 89; def u29_90(node) = @c += 90; def u29_91(node) = @c += 91; def u29_92(node) = @c += 92; def u29_93(node) = @c += 93; def u29_94(node) = @c += 94; def u29_95(node) = @c += 95
  def u29_96(node) = @c += 96; def u29_97(node) = @c += 97; def u29_98(node) = @c += 98; def u29_99(node) = @c += 99; def u29_100(node) = @c += 100; def u29_101(node) = @c += 101; def u29_102(node) = @c += 102; def u29_103(node) = @c += 103
  def u29_104(node) = @c += 104; def u29_105(node) = @c += 105; def u29_106(node) = @c += 106; def u29_107(node) = @c += 107; def u29_108(node) = @c += 108; def u29_109(node) = @c += 109
end
class DtaC30 < DtaBase
  def on_s(node) = @c += node.t.size + 30
  def u30_0(node) = @c += 0; def u30_1(node) = @c += 1; def u30_2(node) = @c += 2; def u30_3(node) = @c += 3; def u30_4(node) = @c += 4; def u30_5(node) = @c += 5; def u30_6(node) = @c += 6; def u30_7(node) = @c += 7
  def u30_8(node) = @c += 8; def u30_9(node) = @c += 9; def u30_10(node) = @c += 10; def u30_11(node) = @c += 11; def u30_12(node) = @c += 12; def u30_13(node) = @c += 13; def u30_14(node) = @c += 14; def u30_15(node) = @c += 15
  def u30_16(node) = @c += 16; def u30_17(node) = @c += 17; def u30_18(node) = @c += 18; def u30_19(node) = @c += 19; def u30_20(node) = @c += 20; def u30_21(node) = @c += 21; def u30_22(node) = @c += 22; def u30_23(node) = @c += 23
  def u30_24(node) = @c += 24; def u30_25(node) = @c += 25; def u30_26(node) = @c += 26; def u30_27(node) = @c += 27; def u30_28(node) = @c += 28; def u30_29(node) = @c += 29; def u30_30(node) = @c += 30; def u30_31(node) = @c += 31
  def u30_32(node) = @c += 32; def u30_33(node) = @c += 33; def u30_34(node) = @c += 34; def u30_35(node) = @c += 35; def u30_36(node) = @c += 36; def u30_37(node) = @c += 37; def u30_38(node) = @c += 38; def u30_39(node) = @c += 39
  def u30_40(node) = @c += 40; def u30_41(node) = @c += 41; def u30_42(node) = @c += 42; def u30_43(node) = @c += 43; def u30_44(node) = @c += 44; def u30_45(node) = @c += 45; def u30_46(node) = @c += 46; def u30_47(node) = @c += 47
  def u30_48(node) = @c += 48; def u30_49(node) = @c += 49; def u30_50(node) = @c += 50; def u30_51(node) = @c += 51; def u30_52(node) = @c += 52; def u30_53(node) = @c += 53; def u30_54(node) = @c += 54; def u30_55(node) = @c += 55
  def u30_56(node) = @c += 56; def u30_57(node) = @c += 57; def u30_58(node) = @c += 58; def u30_59(node) = @c += 59; def u30_60(node) = @c += 60; def u30_61(node) = @c += 61; def u30_62(node) = @c += 62; def u30_63(node) = @c += 63
  def u30_64(node) = @c += 64; def u30_65(node) = @c += 65; def u30_66(node) = @c += 66; def u30_67(node) = @c += 67; def u30_68(node) = @c += 68; def u30_69(node) = @c += 69; def u30_70(node) = @c += 70; def u30_71(node) = @c += 71
  def u30_72(node) = @c += 72; def u30_73(node) = @c += 73; def u30_74(node) = @c += 74; def u30_75(node) = @c += 75; def u30_76(node) = @c += 76; def u30_77(node) = @c += 77; def u30_78(node) = @c += 78; def u30_79(node) = @c += 79
  def u30_80(node) = @c += 80; def u30_81(node) = @c += 81; def u30_82(node) = @c += 82; def u30_83(node) = @c += 83; def u30_84(node) = @c += 84; def u30_85(node) = @c += 85; def u30_86(node) = @c += 86; def u30_87(node) = @c += 87
  def u30_88(node) = @c += 88; def u30_89(node) = @c += 89; def u30_90(node) = @c += 90; def u30_91(node) = @c += 91; def u30_92(node) = @c += 92; def u30_93(node) = @c += 93; def u30_94(node) = @c += 94; def u30_95(node) = @c += 95
  def u30_96(node) = @c += 96; def u30_97(node) = @c += 97; def u30_98(node) = @c += 98; def u30_99(node) = @c += 99; def u30_100(node) = @c += 100; def u30_101(node) = @c += 101; def u30_102(node) = @c += 102; def u30_103(node) = @c += 103
  def u30_104(node) = @c += 104; def u30_105(node) = @c += 105; def u30_106(node) = @c += 106; def u30_107(node) = @c += 107; def u30_108(node) = @c += 108; def u30_109(node) = @c += 109
end
class DtaC31 < DtaBase
  def on_s(node) = @c += node.t.size + 31
  def u31_0(node) = @c += 0; def u31_1(node) = @c += 1; def u31_2(node) = @c += 2; def u31_3(node) = @c += 3; def u31_4(node) = @c += 4; def u31_5(node) = @c += 5; def u31_6(node) = @c += 6; def u31_7(node) = @c += 7
  def u31_8(node) = @c += 8; def u31_9(node) = @c += 9; def u31_10(node) = @c += 10; def u31_11(node) = @c += 11; def u31_12(node) = @c += 12; def u31_13(node) = @c += 13; def u31_14(node) = @c += 14; def u31_15(node) = @c += 15
  def u31_16(node) = @c += 16; def u31_17(node) = @c += 17; def u31_18(node) = @c += 18; def u31_19(node) = @c += 19; def u31_20(node) = @c += 20; def u31_21(node) = @c += 21; def u31_22(node) = @c += 22; def u31_23(node) = @c += 23
  def u31_24(node) = @c += 24; def u31_25(node) = @c += 25; def u31_26(node) = @c += 26; def u31_27(node) = @c += 27; def u31_28(node) = @c += 28; def u31_29(node) = @c += 29; def u31_30(node) = @c += 30; def u31_31(node) = @c += 31
  def u31_32(node) = @c += 32; def u31_33(node) = @c += 33; def u31_34(node) = @c += 34; def u31_35(node) = @c += 35; def u31_36(node) = @c += 36; def u31_37(node) = @c += 37; def u31_38(node) = @c += 38; def u31_39(node) = @c += 39
  def u31_40(node) = @c += 40; def u31_41(node) = @c += 41; def u31_42(node) = @c += 42; def u31_43(node) = @c += 43; def u31_44(node) = @c += 44; def u31_45(node) = @c += 45; def u31_46(node) = @c += 46; def u31_47(node) = @c += 47
  def u31_48(node) = @c += 48; def u31_49(node) = @c += 49; def u31_50(node) = @c += 50; def u31_51(node) = @c += 51; def u31_52(node) = @c += 52; def u31_53(node) = @c += 53; def u31_54(node) = @c += 54; def u31_55(node) = @c += 55
  def u31_56(node) = @c += 56; def u31_57(node) = @c += 57; def u31_58(node) = @c += 58; def u31_59(node) = @c += 59; def u31_60(node) = @c += 60; def u31_61(node) = @c += 61; def u31_62(node) = @c += 62; def u31_63(node) = @c += 63
  def u31_64(node) = @c += 64; def u31_65(node) = @c += 65; def u31_66(node) = @c += 66; def u31_67(node) = @c += 67; def u31_68(node) = @c += 68; def u31_69(node) = @c += 69; def u31_70(node) = @c += 70; def u31_71(node) = @c += 71
  def u31_72(node) = @c += 72; def u31_73(node) = @c += 73; def u31_74(node) = @c += 74; def u31_75(node) = @c += 75; def u31_76(node) = @c += 76; def u31_77(node) = @c += 77; def u31_78(node) = @c += 78; def u31_79(node) = @c += 79
  def u31_80(node) = @c += 80; def u31_81(node) = @c += 81; def u31_82(node) = @c += 82; def u31_83(node) = @c += 83; def u31_84(node) = @c += 84; def u31_85(node) = @c += 85; def u31_86(node) = @c += 86; def u31_87(node) = @c += 87
  def u31_88(node) = @c += 88; def u31_89(node) = @c += 89; def u31_90(node) = @c += 90; def u31_91(node) = @c += 91; def u31_92(node) = @c += 92; def u31_93(node) = @c += 93; def u31_94(node) = @c += 94; def u31_95(node) = @c += 95
  def u31_96(node) = @c += 96; def u31_97(node) = @c += 97; def u31_98(node) = @c += 98; def u31_99(node) = @c += 99; def u31_100(node) = @c += 100; def u31_101(node) = @c += 101; def u31_102(node) = @c += 102; def u31_103(node) = @c += 103
  def u31_104(node) = @c += 104; def u31_105(node) = @c += 105; def u31_106(node) = @c += 106; def u31_107(node) = @c += 107; def u31_108(node) = @c += 108; def u31_109(node) = @c += 109
end
class DtaC32 < DtaBase
  def on_s(node) = @c += node.t.size + 32
  def u32_0(node) = @c += 0; def u32_1(node) = @c += 1; def u32_2(node) = @c += 2; def u32_3(node) = @c += 3; def u32_4(node) = @c += 4; def u32_5(node) = @c += 5; def u32_6(node) = @c += 6; def u32_7(node) = @c += 7
  def u32_8(node) = @c += 8; def u32_9(node) = @c += 9; def u32_10(node) = @c += 10; def u32_11(node) = @c += 11; def u32_12(node) = @c += 12; def u32_13(node) = @c += 13; def u32_14(node) = @c += 14; def u32_15(node) = @c += 15
  def u32_16(node) = @c += 16; def u32_17(node) = @c += 17; def u32_18(node) = @c += 18; def u32_19(node) = @c += 19; def u32_20(node) = @c += 20; def u32_21(node) = @c += 21; def u32_22(node) = @c += 22; def u32_23(node) = @c += 23
  def u32_24(node) = @c += 24; def u32_25(node) = @c += 25; def u32_26(node) = @c += 26; def u32_27(node) = @c += 27; def u32_28(node) = @c += 28; def u32_29(node) = @c += 29; def u32_30(node) = @c += 30; def u32_31(node) = @c += 31
  def u32_32(node) = @c += 32; def u32_33(node) = @c += 33; def u32_34(node) = @c += 34; def u32_35(node) = @c += 35; def u32_36(node) = @c += 36; def u32_37(node) = @c += 37; def u32_38(node) = @c += 38; def u32_39(node) = @c += 39
  def u32_40(node) = @c += 40; def u32_41(node) = @c += 41; def u32_42(node) = @c += 42; def u32_43(node) = @c += 43; def u32_44(node) = @c += 44; def u32_45(node) = @c += 45; def u32_46(node) = @c += 46; def u32_47(node) = @c += 47
  def u32_48(node) = @c += 48; def u32_49(node) = @c += 49; def u32_50(node) = @c += 50; def u32_51(node) = @c += 51; def u32_52(node) = @c += 52; def u32_53(node) = @c += 53; def u32_54(node) = @c += 54; def u32_55(node) = @c += 55
  def u32_56(node) = @c += 56; def u32_57(node) = @c += 57; def u32_58(node) = @c += 58; def u32_59(node) = @c += 59; def u32_60(node) = @c += 60; def u32_61(node) = @c += 61; def u32_62(node) = @c += 62; def u32_63(node) = @c += 63
  def u32_64(node) = @c += 64; def u32_65(node) = @c += 65; def u32_66(node) = @c += 66; def u32_67(node) = @c += 67; def u32_68(node) = @c += 68; def u32_69(node) = @c += 69; def u32_70(node) = @c += 70; def u32_71(node) = @c += 71
  def u32_72(node) = @c += 72; def u32_73(node) = @c += 73; def u32_74(node) = @c += 74; def u32_75(node) = @c += 75; def u32_76(node) = @c += 76; def u32_77(node) = @c += 77; def u32_78(node) = @c += 78; def u32_79(node) = @c += 79
  def u32_80(node) = @c += 80; def u32_81(node) = @c += 81; def u32_82(node) = @c += 82; def u32_83(node) = @c += 83; def u32_84(node) = @c += 84; def u32_85(node) = @c += 85; def u32_86(node) = @c += 86; def u32_87(node) = @c += 87
  def u32_88(node) = @c += 88; def u32_89(node) = @c += 89; def u32_90(node) = @c += 90; def u32_91(node) = @c += 91; def u32_92(node) = @c += 92; def u32_93(node) = @c += 93; def u32_94(node) = @c += 94; def u32_95(node) = @c += 95
  def u32_96(node) = @c += 96; def u32_97(node) = @c += 97; def u32_98(node) = @c += 98; def u32_99(node) = @c += 99; def u32_100(node) = @c += 100; def u32_101(node) = @c += 101; def u32_102(node) = @c += 102; def u32_103(node) = @c += 103
  def u32_104(node) = @c += 104; def u32_105(node) = @c += 105; def u32_106(node) = @c += 106; def u32_107(node) = @c += 107; def u32_108(node) = @c += 108; def u32_109(node) = @c += 109
end
class DtaC33 < DtaBase
  def on_s(node) = @c += node.t.size + 33
  def u33_0(node) = @c += 0; def u33_1(node) = @c += 1; def u33_2(node) = @c += 2; def u33_3(node) = @c += 3; def u33_4(node) = @c += 4; def u33_5(node) = @c += 5; def u33_6(node) = @c += 6; def u33_7(node) = @c += 7
  def u33_8(node) = @c += 8; def u33_9(node) = @c += 9; def u33_10(node) = @c += 10; def u33_11(node) = @c += 11; def u33_12(node) = @c += 12; def u33_13(node) = @c += 13; def u33_14(node) = @c += 14; def u33_15(node) = @c += 15
  def u33_16(node) = @c += 16; def u33_17(node) = @c += 17; def u33_18(node) = @c += 18; def u33_19(node) = @c += 19; def u33_20(node) = @c += 20; def u33_21(node) = @c += 21; def u33_22(node) = @c += 22; def u33_23(node) = @c += 23
  def u33_24(node) = @c += 24; def u33_25(node) = @c += 25; def u33_26(node) = @c += 26; def u33_27(node) = @c += 27; def u33_28(node) = @c += 28; def u33_29(node) = @c += 29; def u33_30(node) = @c += 30; def u33_31(node) = @c += 31
  def u33_32(node) = @c += 32; def u33_33(node) = @c += 33; def u33_34(node) = @c += 34; def u33_35(node) = @c += 35; def u33_36(node) = @c += 36; def u33_37(node) = @c += 37; def u33_38(node) = @c += 38; def u33_39(node) = @c += 39
  def u33_40(node) = @c += 40; def u33_41(node) = @c += 41; def u33_42(node) = @c += 42; def u33_43(node) = @c += 43; def u33_44(node) = @c += 44; def u33_45(node) = @c += 45; def u33_46(node) = @c += 46; def u33_47(node) = @c += 47
  def u33_48(node) = @c += 48; def u33_49(node) = @c += 49; def u33_50(node) = @c += 50; def u33_51(node) = @c += 51; def u33_52(node) = @c += 52; def u33_53(node) = @c += 53; def u33_54(node) = @c += 54; def u33_55(node) = @c += 55
  def u33_56(node) = @c += 56; def u33_57(node) = @c += 57; def u33_58(node) = @c += 58; def u33_59(node) = @c += 59; def u33_60(node) = @c += 60; def u33_61(node) = @c += 61; def u33_62(node) = @c += 62; def u33_63(node) = @c += 63
  def u33_64(node) = @c += 64; def u33_65(node) = @c += 65; def u33_66(node) = @c += 66; def u33_67(node) = @c += 67; def u33_68(node) = @c += 68; def u33_69(node) = @c += 69; def u33_70(node) = @c += 70; def u33_71(node) = @c += 71
  def u33_72(node) = @c += 72; def u33_73(node) = @c += 73; def u33_74(node) = @c += 74; def u33_75(node) = @c += 75; def u33_76(node) = @c += 76; def u33_77(node) = @c += 77; def u33_78(node) = @c += 78; def u33_79(node) = @c += 79
  def u33_80(node) = @c += 80; def u33_81(node) = @c += 81; def u33_82(node) = @c += 82; def u33_83(node) = @c += 83; def u33_84(node) = @c += 84; def u33_85(node) = @c += 85; def u33_86(node) = @c += 86; def u33_87(node) = @c += 87
  def u33_88(node) = @c += 88; def u33_89(node) = @c += 89; def u33_90(node) = @c += 90; def u33_91(node) = @c += 91; def u33_92(node) = @c += 92; def u33_93(node) = @c += 93; def u33_94(node) = @c += 94; def u33_95(node) = @c += 95
  def u33_96(node) = @c += 96; def u33_97(node) = @c += 97; def u33_98(node) = @c += 98; def u33_99(node) = @c += 99; def u33_100(node) = @c += 100; def u33_101(node) = @c += 101; def u33_102(node) = @c += 102; def u33_103(node) = @c += 103
  def u33_104(node) = @c += 104; def u33_105(node) = @c += 105; def u33_106(node) = @c += 106; def u33_107(node) = @c += 107; def u33_108(node) = @c += 108; def u33_109(node) = @c += 109
end
class DtaC34 < DtaBase
  def on_s(node) = @c += node.t.size + 34
  def u34_0(node) = @c += 0; def u34_1(node) = @c += 1; def u34_2(node) = @c += 2; def u34_3(node) = @c += 3; def u34_4(node) = @c += 4; def u34_5(node) = @c += 5; def u34_6(node) = @c += 6; def u34_7(node) = @c += 7
  def u34_8(node) = @c += 8; def u34_9(node) = @c += 9; def u34_10(node) = @c += 10; def u34_11(node) = @c += 11; def u34_12(node) = @c += 12; def u34_13(node) = @c += 13; def u34_14(node) = @c += 14; def u34_15(node) = @c += 15
  def u34_16(node) = @c += 16; def u34_17(node) = @c += 17; def u34_18(node) = @c += 18; def u34_19(node) = @c += 19; def u34_20(node) = @c += 20; def u34_21(node) = @c += 21; def u34_22(node) = @c += 22; def u34_23(node) = @c += 23
  def u34_24(node) = @c += 24; def u34_25(node) = @c += 25; def u34_26(node) = @c += 26; def u34_27(node) = @c += 27; def u34_28(node) = @c += 28; def u34_29(node) = @c += 29; def u34_30(node) = @c += 30; def u34_31(node) = @c += 31
  def u34_32(node) = @c += 32; def u34_33(node) = @c += 33; def u34_34(node) = @c += 34; def u34_35(node) = @c += 35; def u34_36(node) = @c += 36; def u34_37(node) = @c += 37; def u34_38(node) = @c += 38; def u34_39(node) = @c += 39
  def u34_40(node) = @c += 40; def u34_41(node) = @c += 41; def u34_42(node) = @c += 42; def u34_43(node) = @c += 43; def u34_44(node) = @c += 44; def u34_45(node) = @c += 45; def u34_46(node) = @c += 46; def u34_47(node) = @c += 47
  def u34_48(node) = @c += 48; def u34_49(node) = @c += 49; def u34_50(node) = @c += 50; def u34_51(node) = @c += 51; def u34_52(node) = @c += 52; def u34_53(node) = @c += 53; def u34_54(node) = @c += 54; def u34_55(node) = @c += 55
  def u34_56(node) = @c += 56; def u34_57(node) = @c += 57; def u34_58(node) = @c += 58; def u34_59(node) = @c += 59; def u34_60(node) = @c += 60; def u34_61(node) = @c += 61; def u34_62(node) = @c += 62; def u34_63(node) = @c += 63
  def u34_64(node) = @c += 64; def u34_65(node) = @c += 65; def u34_66(node) = @c += 66; def u34_67(node) = @c += 67; def u34_68(node) = @c += 68; def u34_69(node) = @c += 69; def u34_70(node) = @c += 70; def u34_71(node) = @c += 71
  def u34_72(node) = @c += 72; def u34_73(node) = @c += 73; def u34_74(node) = @c += 74; def u34_75(node) = @c += 75; def u34_76(node) = @c += 76; def u34_77(node) = @c += 77; def u34_78(node) = @c += 78; def u34_79(node) = @c += 79
  def u34_80(node) = @c += 80; def u34_81(node) = @c += 81; def u34_82(node) = @c += 82; def u34_83(node) = @c += 83; def u34_84(node) = @c += 84; def u34_85(node) = @c += 85; def u34_86(node) = @c += 86; def u34_87(node) = @c += 87
  def u34_88(node) = @c += 88; def u34_89(node) = @c += 89; def u34_90(node) = @c += 90; def u34_91(node) = @c += 91; def u34_92(node) = @c += 92; def u34_93(node) = @c += 93; def u34_94(node) = @c += 94; def u34_95(node) = @c += 95
  def u34_96(node) = @c += 96; def u34_97(node) = @c += 97; def u34_98(node) = @c += 98; def u34_99(node) = @c += 99; def u34_100(node) = @c += 100; def u34_101(node) = @c += 101; def u34_102(node) = @c += 102; def u34_103(node) = @c += 103
  def u34_104(node) = @c += 104; def u34_105(node) = @c += 105; def u34_106(node) = @c += 106; def u34_107(node) = @c += 107; def u34_108(node) = @c += 108; def u34_109(node) = @c += 109
end
class DtaC35 < DtaBase
  def on_s(node) = @c += node.t.size + 35
  def on_any(node, k = 3) = super + 1
  def u35_0(node) = @c += 0; def u35_1(node) = @c += 1; def u35_2(node) = @c += 2; def u35_3(node) = @c += 3; def u35_4(node) = @c += 4; def u35_5(node) = @c += 5; def u35_6(node) = @c += 6; def u35_7(node) = @c += 7
  def u35_8(node) = @c += 8; def u35_9(node) = @c += 9; def u35_10(node) = @c += 10; def u35_11(node) = @c += 11; def u35_12(node) = @c += 12; def u35_13(node) = @c += 13; def u35_14(node) = @c += 14; def u35_15(node) = @c += 15
  def u35_16(node) = @c += 16; def u35_17(node) = @c += 17; def u35_18(node) = @c += 18; def u35_19(node) = @c += 19; def u35_20(node) = @c += 20; def u35_21(node) = @c += 21; def u35_22(node) = @c += 22; def u35_23(node) = @c += 23
  def u35_24(node) = @c += 24; def u35_25(node) = @c += 25; def u35_26(node) = @c += 26; def u35_27(node) = @c += 27; def u35_28(node) = @c += 28; def u35_29(node) = @c += 29; def u35_30(node) = @c += 30; def u35_31(node) = @c += 31
  def u35_32(node) = @c += 32; def u35_33(node) = @c += 33; def u35_34(node) = @c += 34; def u35_35(node) = @c += 35; def u35_36(node) = @c += 36; def u35_37(node) = @c += 37; def u35_38(node) = @c += 38; def u35_39(node) = @c += 39
  def u35_40(node) = @c += 40; def u35_41(node) = @c += 41; def u35_42(node) = @c += 42; def u35_43(node) = @c += 43; def u35_44(node) = @c += 44; def u35_45(node) = @c += 45; def u35_46(node) = @c += 46; def u35_47(node) = @c += 47
  def u35_48(node) = @c += 48; def u35_49(node) = @c += 49; def u35_50(node) = @c += 50; def u35_51(node) = @c += 51; def u35_52(node) = @c += 52; def u35_53(node) = @c += 53; def u35_54(node) = @c += 54; def u35_55(node) = @c += 55
  def u35_56(node) = @c += 56; def u35_57(node) = @c += 57; def u35_58(node) = @c += 58; def u35_59(node) = @c += 59; def u35_60(node) = @c += 60; def u35_61(node) = @c += 61; def u35_62(node) = @c += 62; def u35_63(node) = @c += 63
  def u35_64(node) = @c += 64; def u35_65(node) = @c += 65; def u35_66(node) = @c += 66; def u35_67(node) = @c += 67; def u35_68(node) = @c += 68; def u35_69(node) = @c += 69; def u35_70(node) = @c += 70; def u35_71(node) = @c += 71
  def u35_72(node) = @c += 72; def u35_73(node) = @c += 73; def u35_74(node) = @c += 74; def u35_75(node) = @c += 75; def u35_76(node) = @c += 76; def u35_77(node) = @c += 77; def u35_78(node) = @c += 78; def u35_79(node) = @c += 79
  def u35_80(node) = @c += 80; def u35_81(node) = @c += 81; def u35_82(node) = @c += 82; def u35_83(node) = @c += 83; def u35_84(node) = @c += 84; def u35_85(node) = @c += 85; def u35_86(node) = @c += 86; def u35_87(node) = @c += 87
  def u35_88(node) = @c += 88; def u35_89(node) = @c += 89; def u35_90(node) = @c += 90; def u35_91(node) = @c += 91; def u35_92(node) = @c += 92; def u35_93(node) = @c += 93; def u35_94(node) = @c += 94; def u35_95(node) = @c += 95
  def u35_96(node) = @c += 96; def u35_97(node) = @c += 97; def u35_98(node) = @c += 98; def u35_99(node) = @c += 99; def u35_100(node) = @c += 100; def u35_101(node) = @c += 101; def u35_102(node) = @c += 102; def u35_103(node) = @c += 103
  def u35_104(node) = @c += 104; def u35_105(node) = @c += 105; def u35_106(node) = @c += 106; def u35_107(node) = @c += 107; def u35_108(node) = @c += 108; def u35_109(node) = @c += 109
end
class DtaC36 < DtaBase
  def on_s(node) = @c += node.t.size + 36
  def u36_0(node) = @c += 0; def u36_1(node) = @c += 1; def u36_2(node) = @c += 2; def u36_3(node) = @c += 3; def u36_4(node) = @c += 4; def u36_5(node) = @c += 5; def u36_6(node) = @c += 6; def u36_7(node) = @c += 7
  def u36_8(node) = @c += 8; def u36_9(node) = @c += 9; def u36_10(node) = @c += 10; def u36_11(node) = @c += 11; def u36_12(node) = @c += 12; def u36_13(node) = @c += 13; def u36_14(node) = @c += 14; def u36_15(node) = @c += 15
  def u36_16(node) = @c += 16; def u36_17(node) = @c += 17; def u36_18(node) = @c += 18; def u36_19(node) = @c += 19; def u36_20(node) = @c += 20; def u36_21(node) = @c += 21; def u36_22(node) = @c += 22; def u36_23(node) = @c += 23
  def u36_24(node) = @c += 24; def u36_25(node) = @c += 25; def u36_26(node) = @c += 26; def u36_27(node) = @c += 27; def u36_28(node) = @c += 28; def u36_29(node) = @c += 29; def u36_30(node) = @c += 30; def u36_31(node) = @c += 31
  def u36_32(node) = @c += 32; def u36_33(node) = @c += 33; def u36_34(node) = @c += 34; def u36_35(node) = @c += 35; def u36_36(node) = @c += 36; def u36_37(node) = @c += 37; def u36_38(node) = @c += 38; def u36_39(node) = @c += 39
  def u36_40(node) = @c += 40; def u36_41(node) = @c += 41; def u36_42(node) = @c += 42; def u36_43(node) = @c += 43; def u36_44(node) = @c += 44; def u36_45(node) = @c += 45; def u36_46(node) = @c += 46; def u36_47(node) = @c += 47
  def u36_48(node) = @c += 48; def u36_49(node) = @c += 49; def u36_50(node) = @c += 50; def u36_51(node) = @c += 51; def u36_52(node) = @c += 52; def u36_53(node) = @c += 53; def u36_54(node) = @c += 54; def u36_55(node) = @c += 55
  def u36_56(node) = @c += 56; def u36_57(node) = @c += 57; def u36_58(node) = @c += 58; def u36_59(node) = @c += 59; def u36_60(node) = @c += 60; def u36_61(node) = @c += 61; def u36_62(node) = @c += 62; def u36_63(node) = @c += 63
  def u36_64(node) = @c += 64; def u36_65(node) = @c += 65; def u36_66(node) = @c += 66; def u36_67(node) = @c += 67; def u36_68(node) = @c += 68; def u36_69(node) = @c += 69; def u36_70(node) = @c += 70; def u36_71(node) = @c += 71
  def u36_72(node) = @c += 72; def u36_73(node) = @c += 73; def u36_74(node) = @c += 74; def u36_75(node) = @c += 75; def u36_76(node) = @c += 76; def u36_77(node) = @c += 77; def u36_78(node) = @c += 78; def u36_79(node) = @c += 79
  def u36_80(node) = @c += 80; def u36_81(node) = @c += 81; def u36_82(node) = @c += 82; def u36_83(node) = @c += 83; def u36_84(node) = @c += 84; def u36_85(node) = @c += 85; def u36_86(node) = @c += 86; def u36_87(node) = @c += 87
  def u36_88(node) = @c += 88; def u36_89(node) = @c += 89; def u36_90(node) = @c += 90; def u36_91(node) = @c += 91; def u36_92(node) = @c += 92; def u36_93(node) = @c += 93; def u36_94(node) = @c += 94; def u36_95(node) = @c += 95
  def u36_96(node) = @c += 96; def u36_97(node) = @c += 97; def u36_98(node) = @c += 98; def u36_99(node) = @c += 99; def u36_100(node) = @c += 100; def u36_101(node) = @c += 101; def u36_102(node) = @c += 102; def u36_103(node) = @c += 103
  def u36_104(node) = @c += 104; def u36_105(node) = @c += 105; def u36_106(node) = @c += 106; def u36_107(node) = @c += 107; def u36_108(node) = @c += 108; def u36_109(node) = @c += 109
end
class DtaC37 < DtaBase
  def on_s(node) = @c += node.t.size + 37
  def u37_0(node) = @c += 0; def u37_1(node) = @c += 1; def u37_2(node) = @c += 2; def u37_3(node) = @c += 3; def u37_4(node) = @c += 4; def u37_5(node) = @c += 5; def u37_6(node) = @c += 6; def u37_7(node) = @c += 7
  def u37_8(node) = @c += 8; def u37_9(node) = @c += 9; def u37_10(node) = @c += 10; def u37_11(node) = @c += 11; def u37_12(node) = @c += 12; def u37_13(node) = @c += 13; def u37_14(node) = @c += 14; def u37_15(node) = @c += 15
  def u37_16(node) = @c += 16; def u37_17(node) = @c += 17; def u37_18(node) = @c += 18; def u37_19(node) = @c += 19; def u37_20(node) = @c += 20; def u37_21(node) = @c += 21; def u37_22(node) = @c += 22; def u37_23(node) = @c += 23
  def u37_24(node) = @c += 24; def u37_25(node) = @c += 25; def u37_26(node) = @c += 26; def u37_27(node) = @c += 27; def u37_28(node) = @c += 28; def u37_29(node) = @c += 29; def u37_30(node) = @c += 30; def u37_31(node) = @c += 31
  def u37_32(node) = @c += 32; def u37_33(node) = @c += 33; def u37_34(node) = @c += 34; def u37_35(node) = @c += 35; def u37_36(node) = @c += 36; def u37_37(node) = @c += 37; def u37_38(node) = @c += 38; def u37_39(node) = @c += 39
  def u37_40(node) = @c += 40; def u37_41(node) = @c += 41; def u37_42(node) = @c += 42; def u37_43(node) = @c += 43; def u37_44(node) = @c += 44; def u37_45(node) = @c += 45; def u37_46(node) = @c += 46; def u37_47(node) = @c += 47
  def u37_48(node) = @c += 48; def u37_49(node) = @c += 49; def u37_50(node) = @c += 50; def u37_51(node) = @c += 51; def u37_52(node) = @c += 52; def u37_53(node) = @c += 53; def u37_54(node) = @c += 54; def u37_55(node) = @c += 55
  def u37_56(node) = @c += 56; def u37_57(node) = @c += 57; def u37_58(node) = @c += 58; def u37_59(node) = @c += 59; def u37_60(node) = @c += 60; def u37_61(node) = @c += 61; def u37_62(node) = @c += 62; def u37_63(node) = @c += 63
  def u37_64(node) = @c += 64; def u37_65(node) = @c += 65; def u37_66(node) = @c += 66; def u37_67(node) = @c += 67; def u37_68(node) = @c += 68; def u37_69(node) = @c += 69; def u37_70(node) = @c += 70; def u37_71(node) = @c += 71
  def u37_72(node) = @c += 72; def u37_73(node) = @c += 73; def u37_74(node) = @c += 74; def u37_75(node) = @c += 75; def u37_76(node) = @c += 76; def u37_77(node) = @c += 77; def u37_78(node) = @c += 78; def u37_79(node) = @c += 79
  def u37_80(node) = @c += 80; def u37_81(node) = @c += 81; def u37_82(node) = @c += 82; def u37_83(node) = @c += 83; def u37_84(node) = @c += 84; def u37_85(node) = @c += 85; def u37_86(node) = @c += 86; def u37_87(node) = @c += 87
  def u37_88(node) = @c += 88; def u37_89(node) = @c += 89; def u37_90(node) = @c += 90; def u37_91(node) = @c += 91; def u37_92(node) = @c += 92; def u37_93(node) = @c += 93; def u37_94(node) = @c += 94; def u37_95(node) = @c += 95
  def u37_96(node) = @c += 96; def u37_97(node) = @c += 97; def u37_98(node) = @c += 98; def u37_99(node) = @c += 99; def u37_100(node) = @c += 100; def u37_101(node) = @c += 101; def u37_102(node) = @c += 102; def u37_103(node) = @c += 103
  def u37_104(node) = @c += 104; def u37_105(node) = @c += 105; def u37_106(node) = @c += 106; def u37_107(node) = @c += 107; def u37_108(node) = @c += 108; def u37_109(node) = @c += 109
end
class DtaC38 < DtaBase
  def on_s(node) = @c += node.t.size + 38
  def u38_0(node) = @c += 0; def u38_1(node) = @c += 1; def u38_2(node) = @c += 2; def u38_3(node) = @c += 3; def u38_4(node) = @c += 4; def u38_5(node) = @c += 5; def u38_6(node) = @c += 6; def u38_7(node) = @c += 7
  def u38_8(node) = @c += 8; def u38_9(node) = @c += 9; def u38_10(node) = @c += 10; def u38_11(node) = @c += 11; def u38_12(node) = @c += 12; def u38_13(node) = @c += 13; def u38_14(node) = @c += 14; def u38_15(node) = @c += 15
  def u38_16(node) = @c += 16; def u38_17(node) = @c += 17; def u38_18(node) = @c += 18; def u38_19(node) = @c += 19; def u38_20(node) = @c += 20; def u38_21(node) = @c += 21; def u38_22(node) = @c += 22; def u38_23(node) = @c += 23
  def u38_24(node) = @c += 24; def u38_25(node) = @c += 25; def u38_26(node) = @c += 26; def u38_27(node) = @c += 27; def u38_28(node) = @c += 28; def u38_29(node) = @c += 29; def u38_30(node) = @c += 30; def u38_31(node) = @c += 31
  def u38_32(node) = @c += 32; def u38_33(node) = @c += 33; def u38_34(node) = @c += 34; def u38_35(node) = @c += 35; def u38_36(node) = @c += 36; def u38_37(node) = @c += 37; def u38_38(node) = @c += 38; def u38_39(node) = @c += 39
  def u38_40(node) = @c += 40; def u38_41(node) = @c += 41; def u38_42(node) = @c += 42; def u38_43(node) = @c += 43; def u38_44(node) = @c += 44; def u38_45(node) = @c += 45; def u38_46(node) = @c += 46; def u38_47(node) = @c += 47
  def u38_48(node) = @c += 48; def u38_49(node) = @c += 49; def u38_50(node) = @c += 50; def u38_51(node) = @c += 51; def u38_52(node) = @c += 52; def u38_53(node) = @c += 53; def u38_54(node) = @c += 54; def u38_55(node) = @c += 55
  def u38_56(node) = @c += 56; def u38_57(node) = @c += 57; def u38_58(node) = @c += 58; def u38_59(node) = @c += 59; def u38_60(node) = @c += 60; def u38_61(node) = @c += 61; def u38_62(node) = @c += 62; def u38_63(node) = @c += 63
  def u38_64(node) = @c += 64; def u38_65(node) = @c += 65; def u38_66(node) = @c += 66; def u38_67(node) = @c += 67; def u38_68(node) = @c += 68; def u38_69(node) = @c += 69; def u38_70(node) = @c += 70; def u38_71(node) = @c += 71
  def u38_72(node) = @c += 72; def u38_73(node) = @c += 73; def u38_74(node) = @c += 74; def u38_75(node) = @c += 75; def u38_76(node) = @c += 76; def u38_77(node) = @c += 77; def u38_78(node) = @c += 78; def u38_79(node) = @c += 79
  def u38_80(node) = @c += 80; def u38_81(node) = @c += 81; def u38_82(node) = @c += 82; def u38_83(node) = @c += 83; def u38_84(node) = @c += 84; def u38_85(node) = @c += 85; def u38_86(node) = @c += 86; def u38_87(node) = @c += 87
  def u38_88(node) = @c += 88; def u38_89(node) = @c += 89; def u38_90(node) = @c += 90; def u38_91(node) = @c += 91; def u38_92(node) = @c += 92; def u38_93(node) = @c += 93; def u38_94(node) = @c += 94; def u38_95(node) = @c += 95
  def u38_96(node) = @c += 96; def u38_97(node) = @c += 97; def u38_98(node) = @c += 98; def u38_99(node) = @c += 99; def u38_100(node) = @c += 100; def u38_101(node) = @c += 101; def u38_102(node) = @c += 102; def u38_103(node) = @c += 103
  def u38_104(node) = @c += 104; def u38_105(node) = @c += 105; def u38_106(node) = @c += 106; def u38_107(node) = @c += 107; def u38_108(node) = @c += 108; def u38_109(node) = @c += 109
end
class DtaC39 < DtaBase
  def on_s(node) = @c += node.t.size + 39
  def u39_0(node) = @c += 0; def u39_1(node) = @c += 1; def u39_2(node) = @c += 2; def u39_3(node) = @c += 3; def u39_4(node) = @c += 4; def u39_5(node) = @c += 5; def u39_6(node) = @c += 6; def u39_7(node) = @c += 7
  def u39_8(node) = @c += 8; def u39_9(node) = @c += 9; def u39_10(node) = @c += 10; def u39_11(node) = @c += 11; def u39_12(node) = @c += 12; def u39_13(node) = @c += 13; def u39_14(node) = @c += 14; def u39_15(node) = @c += 15
  def u39_16(node) = @c += 16; def u39_17(node) = @c += 17; def u39_18(node) = @c += 18; def u39_19(node) = @c += 19; def u39_20(node) = @c += 20; def u39_21(node) = @c += 21; def u39_22(node) = @c += 22; def u39_23(node) = @c += 23
  def u39_24(node) = @c += 24; def u39_25(node) = @c += 25; def u39_26(node) = @c += 26; def u39_27(node) = @c += 27; def u39_28(node) = @c += 28; def u39_29(node) = @c += 29; def u39_30(node) = @c += 30; def u39_31(node) = @c += 31
  def u39_32(node) = @c += 32; def u39_33(node) = @c += 33; def u39_34(node) = @c += 34; def u39_35(node) = @c += 35; def u39_36(node) = @c += 36; def u39_37(node) = @c += 37; def u39_38(node) = @c += 38; def u39_39(node) = @c += 39
  def u39_40(node) = @c += 40; def u39_41(node) = @c += 41; def u39_42(node) = @c += 42; def u39_43(node) = @c += 43; def u39_44(node) = @c += 44; def u39_45(node) = @c += 45; def u39_46(node) = @c += 46; def u39_47(node) = @c += 47
  def u39_48(node) = @c += 48; def u39_49(node) = @c += 49; def u39_50(node) = @c += 50; def u39_51(node) = @c += 51; def u39_52(node) = @c += 52; def u39_53(node) = @c += 53; def u39_54(node) = @c += 54; def u39_55(node) = @c += 55
  def u39_56(node) = @c += 56; def u39_57(node) = @c += 57; def u39_58(node) = @c += 58; def u39_59(node) = @c += 59; def u39_60(node) = @c += 60; def u39_61(node) = @c += 61; def u39_62(node) = @c += 62; def u39_63(node) = @c += 63
  def u39_64(node) = @c += 64; def u39_65(node) = @c += 65; def u39_66(node) = @c += 66; def u39_67(node) = @c += 67; def u39_68(node) = @c += 68; def u39_69(node) = @c += 69; def u39_70(node) = @c += 70; def u39_71(node) = @c += 71
  def u39_72(node) = @c += 72; def u39_73(node) = @c += 73; def u39_74(node) = @c += 74; def u39_75(node) = @c += 75; def u39_76(node) = @c += 76; def u39_77(node) = @c += 77; def u39_78(node) = @c += 78; def u39_79(node) = @c += 79
  def u39_80(node) = @c += 80; def u39_81(node) = @c += 81; def u39_82(node) = @c += 82; def u39_83(node) = @c += 83; def u39_84(node) = @c += 84; def u39_85(node) = @c += 85; def u39_86(node) = @c += 86; def u39_87(node) = @c += 87
  def u39_88(node) = @c += 88; def u39_89(node) = @c += 89; def u39_90(node) = @c += 90; def u39_91(node) = @c += 91; def u39_92(node) = @c += 92; def u39_93(node) = @c += 93; def u39_94(node) = @c += 94; def u39_95(node) = @c += 95
  def u39_96(node) = @c += 96; def u39_97(node) = @c += 97; def u39_98(node) = @c += 98; def u39_99(node) = @c += 99; def u39_100(node) = @c += 100; def u39_101(node) = @c += 101; def u39_102(node) = @c += 102; def u39_103(node) = @c += 103
  def u39_104(node) = @c += 104; def u39_105(node) = @c += 105; def u39_106(node) = @c += 106; def u39_107(node) = @c += 107; def u39_108(node) = @c += 108; def u39_109(node) = @c += 109
end
class DtaCm
  def trig(cb, cops, node) = cops.each { |cop| cop.public_send(cb, node) }
  def one(cop, name, *a, **k) = cop.send(name, *a, **k)
  def pub(cop, name, *a) = cop.public_send(name, *a)
end
cops = [DtaC0.new, DtaC1.new, DtaC2.new, DtaC3.new, DtaC4.new, DtaC5.new, DtaC6.new, DtaC7.new, DtaC8.new, DtaC9.new, DtaC10.new, DtaC11.new, DtaC12.new, DtaC13.new, DtaC14.new, DtaC15.new, DtaC16.new, DtaC17.new, DtaC18.new, DtaC19.new, DtaC20.new, DtaC21.new, DtaC22.new, DtaC23.new, DtaC24.new, DtaC25.new, DtaC26.new, DtaC27.new, DtaC28.new, DtaC29.new, DtaC30.new, DtaC31.new, DtaC32.new, DtaC33.new, DtaC34.new, DtaC35.new, DtaC36.new, DtaC37.new, DtaC38.new, DtaC39.new]
cm = DtaCm.new
node = DtaNode.new
%w[on_s on_any].each { |n| cm.trig(n.to_sym, cops, node) }
p cops.map(&:c).sum, cops[0].c, cops[7].c, cops[39].c
p cm.one(cops[3], :u3_17, node), cm.one(cops[3], "u3_109", node), cm.one(cops[39], :u39_0, node)
p cm.one(cops[1], :on_any, node, 5), cm.one(cops[1], :kw, 1), cm.one(cops[1], :kw, 1, b: 10), cm.one(cops[1], :rest), cm.one(cops[1], :rest, 1, 2, 3)
p cm.one(cops[2], :tag=, :x), cm.one(cops[2], :tag), cm.pub(cops[2], :c), cm.one(cops[2], :hidden, node)
p cops[4].send(:with_blk, 5) { |n| n * 2 }
[[cops[5], :u6_1, [node]], [cops[5], :hidden, [node]], [cops[5], :on_s, []], [cops[5], :nope, [1]]].each do |cop, name, args|
  begin
    p cm.pub(cop, name, *args)
  rescue NoMethodError, ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
