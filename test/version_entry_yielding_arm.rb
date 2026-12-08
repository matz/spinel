# A version entry whose versions are a def that takes a block and a def that
# yields to it (the super leaves the pair to the entry): the entry takes its
# block as a proc, and its arm calls the yielding version's proc form
module Base
  def probe(name) = "base #{name}"
  def stub(name) = "base stub #{name}"
end

class Object
  include Base

  if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def probe(name, &block) = "plain #{name}"
  else
    def probe(name, &block)
      block.call(super(name))
    end
  end
end

p Object.new.probe(1) { |s| s.upcase }
p 2.probe(3) { |s| s.size }

# The same with a RUBY_ENGINE guard, a run-time comparison beside a prepend
# into String (minitest's mock.rb defines Object#stub this way)
module M; end
String.prepend(M)

class Object
  if RUBY_ENGINE == "spinel"
    def stub(name, &block) = raise(NotImplementedError)
  else
    def stub(name, &block)
      block.call(super(name))
    end
  end
end

m = ARGV.empty? ? :respond_to? : :stub
p Object.new.send(m, :x)
