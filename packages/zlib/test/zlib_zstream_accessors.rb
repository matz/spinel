# spinel: int64
# ZStream's accessors as CRuby's: total_out is what libz wrote (what it
# still owes counts once handed over); avail_out the room left in CRuby's
# output buffer, which avail_out= sets and from where the output fills;
# avail_in and flush_next_in the input a block that broke left unread;
# stream_end?, ended? and end are finished?, closed? and close. Input past
# the end of an inflated stream goes through to the output buffer.
require "zlib"
# ---- through a stream
t = "hello text " * 3000
n = (0...40000).map { |i| (i * 7919 % 251) }.pack("C*")
st = ->(z) { [z.total_in, z.total_out, z.avail_in, z.avail_out] }
d = Zlib::Deflate.new
p [:new, st.(d)]
d << t
p [:lt, st.(d)]
a = d.deflate("x")
p [:defl, a.bytesize, st.(d)]
d << n
p [:lt2, st.(d)]
b = d.flush
p [:flush, b.bytesize, st.(d)]
d << n.byteslice(0, 20000)
p [:lt2b, st.(d)]
d.params(1, 0)
p [:params, st.(d)]
c = d.flush_next_out
p [:fno, c.bytesize, st.(d)]
d.avail_out = 5000
p [:ao5000, st.(d)]
d << "abc"
p [:lt3, st.(d)]
d.avail_out = 100
p [:ao100, st.(d)]
f = d.finish
p [:fin, f.bytesize, st.(d), d.stream_end?, d.ended?]
d.reset
p [:reset, st.(d)]
e = Zlib::Deflate.new(6, 31); e.deflate("abc", Zlib::FINISH); p [:gz, st.(e)]
r = Zlib::Deflate.new(6, -15); r.deflate("abc", Zlib::FINISH); p [:raw, st.(r)]
# block mode broken: held input
g = Zlib::Deflate.new
g.deflate(n * 5) { break }
p [:brk, st.(g), g.flush_next_in.bytesize, st.(g)]
p [:brk2, g.finish.bytesize, st.(g)]
# avail_out= before first call: changes chunking?
h = Zlib::Deflate.new
h.avail_out = 50
p [:h, st.(h)]
x = h.deflate(t, Zlib::SYNC_FLUSH)
p [:h2, x.bytesize, st.(h)]
k = Zlib::Deflate.new
k.avail_out = 100000
k << t << n
p [:k, st.(k), k.flush.bytesize]
q = Zlib::Deflate.new
q.close
p [q.ended?, q.closed?, (q.total_out rescue $!.message), (q.stream_end? rescue $!.message), (q.flush_next_in rescue $!.message), (begin; q.avail_out = 3; rescue => e; e.message; end), (q.avail_in rescue $!.message), (q.avail_out rescue $!.message), (q.end rescue $!.message)]
# inflate
z = Zlib.deflate(t) + "tail"
i = Zlib::Inflate.new
p [:inew, st.(i)]
i << z.byteslice(0, 30)
p [:i30, st.(i), i.flush_next_in.bytesize, st.(i)]
o = i.inflate(z.byteslice(30..))
p [:iend, o.bytesize, st.(i), i.stream_end?]
p [:fni, i.flush_next_in, st.(i)]
i2 = Zlib::Inflate.new
i2.avail_out = 777
p [:iao, st.(i2)]
i2 << z
p [:iao2, st.(i2), i2.flush_next_out.bytesize, st.(i2)]
i2.end
p [i2.ended?, (i2.flush_next_out rescue $!.message), (i2.flush_next_in rescue $!.message)]

# ---- a block that breaks, and avail_out=
seed = 7
rnd = ->(n) { seed = (seed * 1103515245 + 12345) & 0xffffffff; (seed >> 16) % n }
noise = (0...100_000).map { rnd.(256) }.pack("C*")
st = ->(z) { [z.total_in, z.total_out, z.avail_in, z.avail_out] }
g = Zlib::Deflate.new
got = []
g.deflate(noise, Zlib::NO_FLUSH) { |c| got << c.bytesize; break }
p [:brk, got, st.(g)]
fi = g.flush_next_in
p [:fni, fi.bytesize, fi == noise.byteslice(noise.bytesize - fi.bytesize, fi.bytesize), st.(g)]
o = g.flush_next_out
p [:fno, o.bytesize, st.(g)]
f = g.finish
p [:fin, f.bytesize, st.(g)]
all = [got, o, f]
# second: break, then continue without flush_next_in
g = Zlib::Deflate.new
g.deflate(noise, Zlib::SYNC_FLUSH) { |c| break }
p [:brk2, st.(g)]
g2 = g.dup rescue p($!)
f = g.finish
p [:fin2, f.bytesize, st.(g)]
# block-form with avail_out set
g = Zlib::Deflate.new
g.avail_out = 40000
sizes = []
g.deflate(noise, Zlib::SYNC_FLUSH) { |c| sizes << c.bytesize }
p [:ao_blk, sizes, st.(g)]
g = Zlib::Deflate.new
g << "x"
g.avail_out = 20
r = g.deflate(noise.byteslice(0, 5000), Zlib::SYNC_FLUSH)
p [:ao_small, r.bytesize, Zlib.crc32(r), st.(g)]
g = Zlib::Deflate.new
g.avail_out = 3000
r = g.deflate(noise.byteslice(0, 2900), Zlib::SYNC_FLUSH)
p [:ao_3000, r.bytesize, Zlib.crc32(r), st.(g)]
g = Zlib::Deflate.new
g.avail_out = 50000
g << noise.byteslice(0, 40000)
p [:ao_lt, st.(g)]
r = g.deflate(noise.byteslice(40000, 30000), Zlib::SYNC_FLUSH)
p [:ao_lt2, r.bytesize, Zlib.crc32(r), st.(g)]
g = Zlib::Deflate.new
(p (g.avail_out = "3") rescue p [$!.class, $!.message])
(p (g.avail_out = 2**40) rescue p [$!.class, $!.message])
p (g.avail_out = 0), st.(g)

# ---- avail_out= sizes, input left unread
[2.9, nil, 0, 1, 100000].each do |v|
  g = Zlib::Deflate.new
  r = begin; g.avail_out = v; [g.avail_out, g.deflate("abc" * 100, Zlib::SYNC_FLUSH).bytesize, g.total_out]; rescue => e; [e.class, e.message]; end
  p [v, r]
end
i = Zlib::Inflate.new; i.avail_out = 5; p i.avail_out; i << Zlib.deflate("abc"); p [i.avail_out, i.total_out, i.flush_next_out]
i = Zlib::Inflate.new; i << Zlib.deflate("abc") + "tail"; p [i.avail_in, i.flush_next_in, i.finished?, (i.finish rescue $!)]
i = Zlib::Inflate.new; i.inflate(Zlib.deflate("abc")); i << "tail"; p [i.avail_in, i.flush_next_in, (i.finish rescue $!)]
d = Zlib::Deflate.new(6, -15)
p((d.deflate("abcabc", 6) rescue $!.class), d.avail_in)
p d.flush_next_in, d.avail_in, d.finish.bytesize

# ---- after close
[Zlib::Deflate.new, Zlib::Inflate.new].each do |z|
  z.close
  [:data_type, :total_in, :total_out, :adler, :avail_in, :avail_out, :finished?, :stream_end?, :closed?, :ended?, :flush_next_in, :flush_next_out, :finish, :reset].each do |m|
    r = begin; z.send(m).inspect; rescue => e; "#{e.class}: #{e.message}"; end
    puts "#{z.class} #{m}: #{r}"
  end
  r = begin; z.avail_out = 10; "ok"; rescue => e; "#{e.class}: #{e.message}"; end
  puts "#{z.class} avail_out=: #{r}"
end

# ---- input past the end
z = Zlib.deflate("hello " * 500)
st = ->(i) { [i.total_in, i.total_out, i.avail_in, i.avail_out] }
i = Zlib::Inflate.new
a = i.inflate(z + "tail1")
p [a.bytesize, st.(i), i.flush_next_out, st.(i)]
i << "more"
p [st.(i), i.inflate("x"), st.(i), i.finish, st.(i)]
i = Zlib::Inflate.new
i << z.byteslice(0, 10) << z.byteslice(10..) + "t" << "u"
p [st.(i), i.finish.bytesize, st.(i)]
i = Zlib::Inflate.new
p [i.inflate(z), st.(i), i.inflate("abc"), st.(i), i.inflate(nil), st.(i)]
i = Zlib::Inflate.new
i.inflate(z)
i.avail_out = 2
i << "abcdef"
p st.(i)

# ---- input past the end of a stream that set_dictionary finished
dict = "hello world dictionary"
d = Zlib::Deflate.new
d.set_dictionary(dict)
z = d.deflate("hello world " * 20, Zlib::FINISH)
[->(i) { i.inflate("") + i.finish }, ->(i) { i << "x"; i.finish }].each do |rest|
  i = Zlib::Inflate.new
  begin
    i.inflate(z + "tail")
  rescue Zlib::NeedDict
    i.set_dictionary(dict)
  end
  out = rest.call(i)
  p [out.bytesize, out.byteslice(out.bytesize - 6, 6)]
end

# a buffer set to no room grows before a run, as CRuby's does
z = Zlib.deflate("abc")
[0, 1].each do |n|
  i = Zlib::Inflate.new
  i.avail_out = n
  i << z.byteslice(0, 2)
  r = [n, i.avail_out]
  i << z.byteslice(2, z.bytesize - 2)
  p r + [i.avail_out, i.flush_next_out]
end
