# In a class body under an `if` the run decides, a block run at once that
# calls a class method reaches the def in effect where it runs, not the
# def of a later reopening, also when the body calls a yielding class
# method and defines a name the runtime calls back (to_s, inspect).

if ARGV.empty?
  class H
    def self.go = yield
    go { 1 }
    def self.f = 2
    def self.to_s = "late"
    p proc { f }.call
    T = Hash.new { |_, k| f + k }
    p T[10]
    l = -> { f }
    p l.call
  end
end

class H
  def self.f = 3
end
p H.f
p proc { H.f }.call

unless ARGV.size > 3
  class G
    def self.go = yield
    go { 1 }
    def self.f = :first
    def self.inspect = "G!"
    p proc { f }.call
  end
end

class G
  def self.f = :second
end
p G.f
p G
