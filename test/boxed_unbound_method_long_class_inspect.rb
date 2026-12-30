# Boxed Method#unbind on a Class.new class whose expanded name lands within
# 7 bytes of sp_bm_desc_tpl's initial buffer capacity must grow the buffer
# before rewriting "#<Method: " to "#<UnboundMethod: ".
def clean(s) = s.sub(/ \S+:\d+>/, ">")
def unbind_it(x) = x.unbind

c = Class.new { def m; 1; end }
[158, 161, 163].each do |len|
  c.set_temporary_name("m" * len)
  u = unbind_it([c.new.method(:m), 1][0])
  puts clean(u.inspect)
end
