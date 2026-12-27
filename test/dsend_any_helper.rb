# Sends of a computed name on receivers of no known class, past the count of
# names from which they share one dispatch: each reaches what its own would,
# with the arguments and the block it was given.
class Base
  attr_accessor :level
  def initialize(level = 1) = @level = level
  def plain = "plain #{@level}"
  def one(a) = [:one, a]
  def opt(a, b = 2) = [:opt, a, b]
  def rest(*a) = [:rest, a]
  def key(a, k: 0) = [:key, a, k]
  def blk(a) = block_given? ? yield(a) : [:no_block, a]
  def passes(a, &b) = [a, b&.call(a)]
  def each_two
    yield 1
    yield 2
    :each_two
  end
  def fails(a) = raise(ArgumentError, "failed #{a}")
  private def hidden(a) = [:hidden, a]
end
class Sub < Base
  def one(a) = [:sub, *super]
  alias other_one one
end
class Miss
  def method_missing(name, *args, &blk)
    return super unless name.to_s.start_with?("may_")
    [name, args, blk&.call]
  end
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("may_")
end
class Many
  def m0 = 0
  def m1 = 1
  def m2 = 2
  def m3 = 3
  def m4 = 4
  def m5 = 5
  def m6 = 6
  def m7 = 7
  def m8 = 8
  def m9 = 9
  def m10 = 10
  def m11 = 11
  def m12 = 12
  def m13 = 13
  def m14 = 14
  def m15 = 15
  def m16 = 16
  def m17 = 17
  def m18 = 18
  def m19 = 19
  def m20 = 20
  def m21 = 21
  def m22 = 22
  def m23 = 23
  def m24 = 24
  def m25 = 25
  def m26 = 26
  def m27 = 27
  def m28 = 28
  def m29 = 29
  def m30 = 30
  def m31 = 31
  def m32 = 32
  def m33 = 33
  def m34 = 34
  def m35 = 35
  def m36 = 36
  def m37 = 37
  def m38 = 38
  def m39 = 39
  def m40 = 40
  def m41 = 41
  def m42 = 42
  def m43 = 43
  def m44 = 44
  def m45 = 45
  def m46 = 46
  def m47 = 47
  def m48 = 48
  def m49 = 49
  def m50 = 50
  def m51 = 51
  def m52 = 52
  def m53 = 53
  def m54 = 54
  def m55 = 55
  def m56 = 56
  def m57 = 57
  def m58 = 58
  def m59 = 59
  def m60 = 60
  def m61 = 61
  def m62 = 62
  def m63 = 63
  def m64 = 64
  def m65 = 65
  def m66 = 66
  def m67 = 67
  def m68 = 68
  def m69 = 69
  def m70 = 70
  def m71 = 71
  def m72 = 72
  def m73 = 73
  def m74 = 74
  def m75 = 75
  def m76 = 76
  def m77 = 77
  def m78 = 78
  def m79 = 79
  def m80 = 80
  def m81 = 81
  def m82 = 82
  def m83 = 83
  def m84 = 84
  def m85 = 85
  def m86 = 86
  def m87 = 87
  def m88 = 88
  def m89 = 89
  def m90 = 90
  def m91 = 91
  def m92 = 92
  def m93 = 93
  def m94 = 94
  def m95 = 95
  def m96 = 96
  def m97 = 97
  def m98 = 98
  def m99 = 99
  def m100 = 100
  def m101 = 101
  def m102 = 102
  def m103 = 103
  def m104 = 104
  def m105 = 105
  def m106 = 106
  def m107 = 107
  def m108 = 108
  def m109 = 109
  def m110 = 110
  def m111 = 111
  def m112 = 112
  def m113 = 113
  def m114 = 114
  def m115 = 115
  def m116 = 116
  def m117 = 117
  def m118 = 118
  def m119 = 119
  def m120 = 120
  def m121 = 121
  def m122 = 122
  def m123 = 123
  def m124 = 124
  def m125 = 125
  def m126 = 126
  def m127 = 127
  def m128 = 128
  def m129 = 129
  def m130 = 130
  def m131 = 131
  def m132 = 132
  def m133 = 133
  def m134 = 134
  def m135 = 135
  def m136 = 136
  def m137 = 137
  def m138 = 138
  def m139 = 139
  def m140 = 140
  def m141 = 141
  def m142 = 142
  def m143 = 143
  def m144 = 144
  def m145 = 145
  def m146 = 146
  def m147 = 147
  def m148 = 148
  def m149 = 149
  def m150 = 150
  def m151 = 151
  def m152 = 152
  def m153 = 153
  def m154 = 154
  def m155 = 155
  def m156 = 156
  def m157 = 157
  def m158 = 158
  def m159 = 159
  def m160 = 160
  def m161 = 161
  def m162 = 162
  def m163 = 163
  def m164 = 164
  def m165 = 165
  def m166 = 166
  def m167 = 167
  def m168 = 168
  def m169 = 169
  def m170 = 170
  def m171 = 171
  def m172 = 172
  def m173 = 173
  def m174 = 174
  def m175 = 175
  def m176 = 176
  def m177 = 177
  def m178 = 178
  def m179 = 179
  def m180 = 180
  def m181 = 181
  def m182 = 182
  def m183 = 183
  def m184 = 184
  def m185 = 185
  def m186 = 186
  def m187 = 187
  def m188 = 188
  def m189 = 189
  def m190 = 190
  def m191 = 191
  def m192 = 192
  def m193 = 193
  def m194 = 194
  def m195 = 195
  def m196 = 196
  def m197 = 197
  def m198 = 198
  def m199 = 199
  def m200 = 200
  def m201 = 201
  def m202 = 202
  def m203 = 203
  def m204 = 204
  def m205 = 205
  def m206 = 206
  def m207 = 207
  def m208 = 208
  def m209 = 209
  def m210 = 210
  def m211 = 211
  def m212 = 212
  def m213 = 213
  def m214 = 214
  def m215 = 215
  def m216 = 216
  def m217 = 217
  def m218 = 218
  def m219 = 219
  def m220 = 220
  def m221 = 221
  def m222 = 222
  def m223 = 223
  def m224 = 224
  def m225 = 225
  def m226 = 226
  def m227 = 227
  def m228 = 228
  def m229 = 229
  def m230 = 230
  def m231 = 231
  def m232 = 232
  def m233 = 233
  def m234 = 234
  def m235 = 235
  def m236 = 236
  def m237 = 237
  def m238 = 238
  def m239 = 239
  def m240 = 240
  def m241 = 241
  def m242 = 242
  def m243 = 243
  def m244 = 244
  def m245 = 245
  def m246 = 246
  def m247 = 247
  def m248 = 248
  def m249 = 249
  def m250 = 250
  def m251 = 251
  def m252 = 252
  def m253 = 253
  def m254 = 254
  def m255 = 255
  def m256 = 256
  def m257 = 257
  def m258 = 258
  def m259 = 259
  def m260 = 260
  def m261 = 261
  def m262 = 262
  def m263 = 263
  def m264 = 264
  def m265 = 265
  def m266 = 266
  def m267 = 267
  def m268 = 268
  def m269 = 269
  def m270 = 270
  def m271 = 271
  def m272 = 272
  def m273 = 273
  def m274 = 274
  def m275 = 275
  def m276 = 276
  def m277 = 277
  def m278 = 278
  def m279 = 279
  def m280 = 280
  def m281 = 281
  def m282 = 282
  def m283 = 283
  def m284 = 284
  def m285 = 285
  def m286 = 286
  def m287 = 287
  def m288 = 288
  def m289 = 289
  def m290 = 290
  def m291 = 291
  def m292 = 292
  def m293 = 293
  def m294 = 294
  def m295 = 295
  def m296 = 296
  def m297 = 297
  def m298 = 298
  def m299 = 299
end
class Call
  def initialize(record, name, args) = (@record, @name, @args = record, name, args)
  def splat = @record.__send__(@name.to_s + "", *@args)
  def splat_too = @record.send("#{@name}", *@args)
  def pub = @record.public_send("#{@name}", *@args)
  def with_block(&b) = @record.send("#{@name}", *@args, &b)
  def lead(x) = @record.send("#{@name}", x, *@args)
end
def try
  yield
rescue NoMethodError, ArgumentError => e
  "#{e.class}: #{e.message}"
end
objects = [Base.new, Sub.new(3), Miss.new, "text", [3, 1, 2], { a: 1 }, 7, nil, :sym]
# (not a builtin's method: a splatted send has no arm for one)
calls = [[:plain, []], [:one, [5]], [:opt, [5]], [:opt, [5, 6]], [:rest, []], [:rest, [1, 2, 3]], [:blk, [4]],
         [:passes, [4]], [:level, []], [:level=, [9]], [:level, []], [:hidden, [1]], [:fails, [1]], [:one, []],
         [:one, [1, 2]], [:other_one, [8]], [:may_go, [1]], [:nothing, []]]
objects.each do |o|
  calls.each do |name, args|
    c = Call.new(o, name, args)
    p [name, try { c.splat }, try { c.splat_too }, try { c.pub }]
  end
end
objects.first(3).each do |o|
  p try { Call.new(o, :blk, [4]).with_block { |x| x * 10 } }
  p try { Call.new(o, :passes, [4]).with_block { |x| x * 10 } }
  p try { Call.new(o, :may_run, [4]).with_block { :ran } }
  p try { Call.new(o, :opt, [6]).lead(5) }
end
seen = []
p try { Call.new(objects[ARGV.size], :each_two, []).with_block { |x| seen << x } }
p seen
p Many.new.m0
# (a class with a method_missing takes there a name only another class has)
class Proxy
  def method_missing(name, *args, &blk) = [:proxy, name, args, blk&.call(2)]
  def respond_to_missing?(name, priv = false) = true
end
mixed = [Base.new, Proxy.new]
mixed.each do |o|
  c = Call.new(o, :one, [5])
  p c.splat, c.splat_too, c.pub, Call.new(o, :opt, [6]).lead(4)
  p Call.new(o, :blk, [4]).with_block { |x| x + 1 }
end
