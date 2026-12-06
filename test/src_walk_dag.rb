# Branching source-widening DAGs for Array and Hash plus captured define_method
# locals: verifies widening matches CRuby and does not collide across scopes.

def a0(x) = [1, 2]
def a1(x); case x when 0 then a0(x) when 1 then a0(x) else a0(x) end; end
def a2(x); case x when 0 then a1(x) when 1 then a1(x) else a1(x) end; end
def a3(x); case x when 0 then a2(x) when 1 then a2(x) else a2(x) end; end
def a4(x); case x when 0 then a3(x) when 1 then a3(x) else a3(x) end; end
def a5(x); case x when 0 then a4(x) when 1 then a4(x) else a4(x) end; end

res_a = a5(ARGV.size)
res_a << "s"
p res_a

def h0(x) = { a: 1 }
def h1(x); case x when 0 then h0(x) when 1 then h0(x) else h0(x) end; end
def h2(x); case x when 0 then h1(x) when 1 then h1(x) else h1(x) end; end
def h3(x); case x when 0 then h2(x) when 1 then h2(x) else h2(x) end; end
def h4(x); case x when 0 then h3(x) when 1 then h3(x) else h3(x) end; end

res_h = h4(ARGV.size)
res_h["k"] = "v"
p res_h

class CapturedSrc
  def self.install
    shared_a = [1, 2]
    shared_h = { a: 1 }
    define_method(:widen_both) do
      la = shared_a
      la = shared_a
      la << "x"
      lh = shared_h
      lh = shared_h
      lh["k"] = "y"
      [la, lh]
    end
  end
  install
end

p CapturedSrc.new.widen_both
