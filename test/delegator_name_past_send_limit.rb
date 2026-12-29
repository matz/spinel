# A delegator's call is handed to its method_missing, whose forwarding send
# has an arm for each name the call can carry. With a computed name reaching
# method_missing too (public_send(name)) and 256 or more methods in the
# program, a name past the first 256 had no arm, and `list.map` raised
# "undefined method 'map' for an instance of Array".
class Unused
  def unused0 = 0; def unused1 = 1; def unused2 = 2; def unused3 = 3; def unused4 = 4; def unused5 = 5
  def unused6 = 6; def unused7 = 7; def unused8 = 8; def unused9 = 9; def unused10 = 10; def unused11 = 11
  def unused12 = 12; def unused13 = 13; def unused14 = 14; def unused15 = 15; def unused16 = 16; def unused17 = 17
  def unused18 = 18; def unused19 = 19; def unused20 = 20; def unused21 = 21; def unused22 = 22; def unused23 = 23
  def unused24 = 24; def unused25 = 25; def unused26 = 26; def unused27 = 27; def unused28 = 28; def unused29 = 29
  def unused30 = 30; def unused31 = 31; def unused32 = 32; def unused33 = 33; def unused34 = 34; def unused35 = 35
  def unused36 = 36; def unused37 = 37; def unused38 = 38; def unused39 = 39; def unused40 = 40; def unused41 = 41
  def unused42 = 42; def unused43 = 43; def unused44 = 44; def unused45 = 45; def unused46 = 46; def unused47 = 47
  def unused48 = 48; def unused49 = 49; def unused50 = 50; def unused51 = 51; def unused52 = 52; def unused53 = 53
  def unused54 = 54; def unused55 = 55; def unused56 = 56; def unused57 = 57; def unused58 = 58; def unused59 = 59
  def unused60 = 60; def unused61 = 61; def unused62 = 62; def unused63 = 63; def unused64 = 64; def unused65 = 65
  def unused66 = 66; def unused67 = 67; def unused68 = 68; def unused69 = 69; def unused70 = 70; def unused71 = 71
  def unused72 = 72; def unused73 = 73; def unused74 = 74; def unused75 = 75; def unused76 = 76; def unused77 = 77
  def unused78 = 78; def unused79 = 79; def unused80 = 80; def unused81 = 81; def unused82 = 82; def unused83 = 83
  def unused84 = 84; def unused85 = 85; def unused86 = 86; def unused87 = 87; def unused88 = 88; def unused89 = 89
  def unused90 = 90; def unused91 = 91; def unused92 = 92; def unused93 = 93; def unused94 = 94; def unused95 = 95
  def unused96 = 96; def unused97 = 97; def unused98 = 98; def unused99 = 99; def unused100 = 100; def unused101 = 101
  def unused102 = 102; def unused103 = 103; def unused104 = 104; def unused105 = 105; def unused106 = 106; def unused107 = 107
  def unused108 = 108; def unused109 = 109; def unused110 = 110; def unused111 = 111; def unused112 = 112; def unused113 = 113
  def unused114 = 114; def unused115 = 115; def unused116 = 116; def unused117 = 117; def unused118 = 118; def unused119 = 119
  def unused120 = 120; def unused121 = 121; def unused122 = 122; def unused123 = 123; def unused124 = 124; def unused125 = 125
  def unused126 = 126; def unused127 = 127; def unused128 = 128; def unused129 = 129; def unused130 = 130; def unused131 = 131
  def unused132 = 132; def unused133 = 133; def unused134 = 134; def unused135 = 135; def unused136 = 136; def unused137 = 137
  def unused138 = 138; def unused139 = 139; def unused140 = 140; def unused141 = 141; def unused142 = 142; def unused143 = 143
  def unused144 = 144; def unused145 = 145; def unused146 = 146; def unused147 = 147; def unused148 = 148; def unused149 = 149
  def unused150 = 150; def unused151 = 151; def unused152 = 152; def unused153 = 153; def unused154 = 154; def unused155 = 155
  def unused156 = 156; def unused157 = 157; def unused158 = 158; def unused159 = 159; def unused160 = 160; def unused161 = 161
  def unused162 = 162; def unused163 = 163; def unused164 = 164; def unused165 = 165; def unused166 = 166; def unused167 = 167
  def unused168 = 168; def unused169 = 169; def unused170 = 170; def unused171 = 171; def unused172 = 172; def unused173 = 173
  def unused174 = 174; def unused175 = 175; def unused176 = 176; def unused177 = 177; def unused178 = 178; def unused179 = 179
  def unused180 = 180; def unused181 = 181; def unused182 = 182; def unused183 = 183; def unused184 = 184; def unused185 = 185
  def unused186 = 186; def unused187 = 187; def unused188 = 188; def unused189 = 189; def unused190 = 190; def unused191 = 191
  def unused192 = 192; def unused193 = 193; def unused194 = 194; def unused195 = 195; def unused196 = 196; def unused197 = 197
  def unused198 = 198; def unused199 = 199; def unused200 = 200; def unused201 = 201; def unused202 = 202; def unused203 = 203
  def unused204 = 204; def unused205 = 205; def unused206 = 206; def unused207 = 207; def unused208 = 208; def unused209 = 209
  def unused210 = 210; def unused211 = 211; def unused212 = 212; def unused213 = 213; def unused214 = 214; def unused215 = 215
  def unused216 = 216; def unused217 = 217; def unused218 = 218; def unused219 = 219; def unused220 = 220; def unused221 = 221
  def unused222 = 222; def unused223 = 223; def unused224 = 224; def unused225 = 225; def unused226 = 226; def unused227 = 227
  def unused228 = 228; def unused229 = 229; def unused230 = 230; def unused231 = 231; def unused232 = 232; def unused233 = 233
  def unused234 = 234; def unused235 = 235; def unused236 = 236; def unused237 = 237; def unused238 = 238; def unused239 = 239
  def unused240 = 240; def unused241 = 241; def unused242 = 242; def unused243 = 243; def unused244 = 244; def unused245 = 245
  def unused246 = 246; def unused247 = 247; def unused248 = 248; def unused249 = 249; def unused250 = 250; def unused251 = 251
  def unused252 = 252; def unused253 = 253; def unused254 = 254; def unused255 = 255; def unused256 = 256; def unused257 = 257
  def unused258 = 258; def unused259 = 259; def unused260 = 260; def unused261 = 261; def unused262 = 262; def unused263 = 263
  def unused264 = 264; def unused265 = 265; def unused266 = 266; def unused267 = 267; def unused268 = 268; def unused269 = 269
  def unused270 = 270; def unused271 = 271; def unused272 = 272; def unused273 = 273; def unused274 = 274; def unused275 = 275
  def unused276 = 276; def unused277 = 277; def unused278 = 278; def unused279 = 279; def unused280 = 280; def unused281 = 281
  def unused282 = 282; def unused283 = 283; def unused284 = 284; def unused285 = 285; def unused286 = 286; def unused287 = 287
  def unused288 = 288; def unused289 = 289; def unused290 = 290; def unused291 = 291; def unused292 = 292; def unused293 = 293
  def unused294 = 294; def unused295 = 295; def unused296 = 296; def unused297 = 297; def unused298 = 298; def unused299 = 299
end

require "delegate"

class List < SimpleDelegator
end

class Other
  def hello = "hello from other"
end

# a computed name, on a receiver that may be the delegator
def call_each(objects, name)
  objects.each { |o| puts o.public_send(name) if o.respond_to?(name) }
end

list = List.new(["a", "b"])
call_each([Other.new, list, 1], ARGV.fetch(0, "hel") + "lo")
puts list.size
puts list.map(&:upcase).inspect
puts list.map { |x| x + "!" }.inspect
puts list.select { |x| x > "a" }.inspect
puts list.first
puts list.last
puts list.reverse.inspect
puts list.each_slice(1).to_a.inspect
