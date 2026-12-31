s = +"a\xffb"
blk = proc { |bad| "?" }
out = s.scrub(&(s << "z" * 1024; blk))
p [out.bytesize, out[0, 4], out[-1]]
t = +"a\xffb"
result = t.scrub(&(t << "z" * 1024; nil))
p [result.bytesize, result[0, 4], result[-1]]
