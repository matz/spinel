# A reopened Array#[]= or Hash#[]= as a multiple-assignment target takes
# a key that is an Integer or nil, beside a key from a method call.
class Array
  def []=(i, v)
    puts "aset #{i.inspect} #{v}"
  end
end
class Hash
  def []=(k, v)
    puts "set #{k.inspect} #{v}"
    store(k, v)
  end
end
def akey = 3
ai = (1 if ARGV.size > 5)
aa = []
aa[akey], aa[ai] = 5, 6
aa[ai], aa[akey] = 7, 8
h = {}
h[akey], h[ai] = 1, 2
p h
