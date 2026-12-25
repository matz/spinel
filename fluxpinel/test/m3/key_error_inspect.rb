# The message of a KeyError, where the inspect of the key raises, throws or exits
class Bad < Array; def inspect = raise(IOError, "in"); end
class Exc < RuntimeError; def inspect = raise(IOError, "in"); end
class Obj; def inspect = raise(IOError, "in"); end
class Thr < Array; def inspect = throw(:x, 1); end
class Ext < Array; def inspect = exit(3); end
class Nst < Array; def inspect = ({}.fetch(Bad.new) rescue $!.class.to_s); end
def show(e) = puts("#{e.class}: #{e.message.sub(/0x\h+/, "X")} #{e.key.class} #{e.receiver.size}")
keys = [Bad.new([1]), Exc.new("m"), Obj.new, Thr.new, Ext.new, Nst.new, "k" * 100, "k" * 63, "k" * 64, "\u00e9" * 70, :sym, nil, 1.5, [1, "a"]]
r = catch(:x) do
  keys.each do |k|
    {}.fetch(k)
  rescue KeyError => e
    show(e)
  end
  keys.first(5).each do |k|
    { 1 => 2 }.fetch_values(1, k)
  rescue KeyError => e
    show(e)
  end
  :end
end
p r
begin
  begin
    raise "first"
  rescue
    {}.fetch(Bad.new)
  end
rescue KeyError => e
  p e.cause
end
["zz\"q\n", Class.new(String) { def inspect = raise("no") }.new("zz")].each do |k|
  ENV.fetch(k)
rescue KeyError => e
  p e.message, e.key.size
end
