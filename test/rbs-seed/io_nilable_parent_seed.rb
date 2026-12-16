# spinel: rbs-seed-run
# A subclass seeds `@io: IO` under its parent's `@io: IO?`: the child's
# seed is not nilable, and a boxed nil stored there raises TypeError, as
# for a class with no parent. The parent's slot takes nil, and so does that
# of a subclass that seeds none of its own. An IO slot stays typed under a
# nilable seed, so the check reads which classes take nil. CRuby, which
# reads no seed, stores nil; the signature is the program's contract here.
class NilIoParent
  def set(x)
    @io = x
  end
  def get = @io
end
class NilIoChild < NilIoParent
  def put(x)
    @io = x
  end
end
class NilIoHeir < NilIoParent
  def put(x)
    @io = x
  end
end
def try(t)
  r = yield
  puts "#{t}: #{r.inspect}"
rescue TypeError => e
  puts "#{t}: TypeError #{e.message}"
end
v = [$stdout, nil, 3][ARGV.size + 1]
try("parent nil") { o = NilIoParent.new; o.set(v); o.get }
try("child nil") { o = NilIoChild.new; o.put(v); o.get }
try("heir nil") { o = NilIoHeir.new; o.put(v); o.get }
w = [$stdout, nil, 3][ARGV.size]
try("child io") { o = NilIoChild.new; o.put(w); o.get.class }
