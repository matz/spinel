# A `send` of a computed name on a receiver of no known class stays Kernel's
# where a class of the program answers `__send__` itself, in a program of as
# many names as gives such sends one shared helper.
class Own
  def __send__(*a) = [:own_dunder, a]
  def ping(*a) = [:ping, a]
end
class Other
  def ping(*a) = [:other, a]
end
class Many
  def m000 = 0; def m001 = 1; def m002 = 2; def m003 = 3
  def m004 = 4; def m005 = 5; def m006 = 6; def m007 = 7
  def m008 = 8; def m009 = 9; def m010 = 10; def m011 = 11
  def m012 = 12; def m013 = 13; def m014 = 14; def m015 = 15
  def m016 = 16; def m017 = 17; def m018 = 18; def m019 = 19
  def m020 = 20; def m021 = 21; def m022 = 22; def m023 = 23
  def m024 = 24; def m025 = 25; def m026 = 26; def m027 = 27
  def m028 = 28; def m029 = 29; def m030 = 30; def m031 = 31
  def m032 = 32; def m033 = 33; def m034 = 34; def m035 = 35
  def m036 = 36; def m037 = 37; def m038 = 38; def m039 = 39
  def m040 = 40; def m041 = 41; def m042 = 42; def m043 = 43
  def m044 = 44; def m045 = 45; def m046 = 46; def m047 = 47
  def m048 = 48; def m049 = 49; def m050 = 50; def m051 = 51
  def m052 = 52; def m053 = 53; def m054 = 54; def m055 = 55
  def m056 = 56; def m057 = 57; def m058 = 58; def m059 = 59
  def m060 = 60; def m061 = 61; def m062 = 62; def m063 = 63
  def m064 = 64; def m065 = 65; def m066 = 66; def m067 = 67
  def m068 = 68; def m069 = 69; def m070 = 70; def m071 = 71
  def m072 = 72; def m073 = 73; def m074 = 74; def m075 = 75
  def m076 = 76; def m077 = 77; def m078 = 78; def m079 = 79
  def m080 = 80; def m081 = 81; def m082 = 82; def m083 = 83
  def m084 = 84; def m085 = 85; def m086 = 86; def m087 = 87
  def m088 = 88; def m089 = 89; def m090 = 90; def m091 = 91
  def m092 = 92; def m093 = 93; def m094 = 94; def m095 = 95
  def m096 = 96; def m097 = 97; def m098 = 98; def m099 = 99
  def m100 = 100; def m101 = 101; def m102 = 102; def m103 = 103
  def m104 = 104; def m105 = 105; def m106 = 106; def m107 = 107
  def m108 = 108; def m109 = 109; def m110 = 110; def m111 = 111
  def m112 = 112; def m113 = 113; def m114 = 114; def m115 = 115
  def m116 = 116; def m117 = 117; def m118 = 118; def m119 = 119
  def m120 = 120; def m121 = 121; def m122 = 122; def m123 = 123
  def m124 = 124; def m125 = 125; def m126 = 126; def m127 = 127
  def m128 = 128; def m129 = 129; def m130 = 130; def m131 = 131
  def m132 = 132; def m133 = 133; def m134 = 134; def m135 = 135
  def m136 = 136; def m137 = 137; def m138 = 138; def m139 = 139
  def m140 = 140; def m141 = 141; def m142 = 142; def m143 = 143
  def m144 = 144; def m145 = 145; def m146 = 146; def m147 = 147
  def m148 = 148; def m149 = 149; def m150 = 150; def m151 = 151
  def m152 = 152; def m153 = 153; def m154 = 154; def m155 = 155
  def m156 = 156; def m157 = 157; def m158 = 158; def m159 = 159
  def m160 = 160; def m161 = 161; def m162 = 162; def m163 = 163
  def m164 = 164; def m165 = 165; def m166 = 166; def m167 = 167
  def m168 = 168; def m169 = 169; def m170 = 170; def m171 = 171
  def m172 = 172; def m173 = 173; def m174 = 174; def m175 = 175
  def m176 = 176; def m177 = 177; def m178 = 178; def m179 = 179
  def m180 = 180; def m181 = 181; def m182 = 182; def m183 = 183
  def m184 = 184; def m185 = 185; def m186 = 186; def m187 = 187
  def m188 = 188; def m189 = 189; def m190 = 190; def m191 = 191
  def m192 = 192; def m193 = 193; def m194 = 194; def m195 = 195
  def m196 = 196; def m197 = 197; def m198 = 198; def m199 = 199
  def m200 = 200; def m201 = 201; def m202 = 202; def m203 = 203
  def m204 = 204; def m205 = 205; def m206 = 206; def m207 = 207
  def m208 = 208; def m209 = 209; def m210 = 210; def m211 = 211
  def m212 = 212; def m213 = 213; def m214 = 214; def m215 = 215
  def m216 = 216; def m217 = 217; def m218 = 218; def m219 = 219
  def m220 = 220; def m221 = 221; def m222 = 222; def m223 = 223
  def m224 = 224; def m225 = 225; def m226 = 226; def m227 = 227
  def m228 = 228; def m229 = 229; def m230 = 230; def m231 = 231
  def m232 = 232; def m233 = 233; def m234 = 234; def m235 = 235
  def m236 = 236; def m237 = 237; def m238 = 238; def m239 = 239
  def m240 = 240; def m241 = 241; def m242 = 242; def m243 = 243
  def m244 = 244; def m245 = 245; def m246 = 246; def m247 = 247
  def m248 = 248; def m249 = 249; def m250 = 250; def m251 = 251
  def m252 = 252; def m253 = 253; def m254 = 254; def m255 = 255
  def m256 = 256; def m257 = 257; def m258 = 258; def m259 = 259
end
def by_send(r, m, *a) = r.send("#{m}", *a)
def by_send_block(r, m, *a, &b) = r.send("#{m}", *a, &b)
def by_public(r, m, *a) = r.public_send("#{m}", *a)
[Own.new, Other.new].each do |r|
  p by_send(r, "ping", 1)
  p by_send_block(r, "ping", 2) { 3 }
  p by_public(r, "ping", 4)
end
p by_send(Many.new, "m259")
