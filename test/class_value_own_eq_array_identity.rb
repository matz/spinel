# An Array search compares the same class value by identity before asking the
# class's own `==`; a different class still asks it.  CRuby's rb_equal does
# this, and Hash#has_value?, Struct#== and assoc use the same compare.
$d = 0
class C; end
class D
  def self.==(o)
    $d += 1
    false
  end
end
class N
  def self.==(o)
    $d += 1
    nil
  end
end
class S
  def self.==(o)
    $d += 1
    :yes
  end
end

def run(label)
  $d = 0
  r = yield
  p [label, r, $d]
end

xs = [C, D]
run("include? D") { xs.include?(D) }
run("index D") { xs.index(D) }
run("rindex D") { xs.rindex(D) }
run("count D") { xs.count(D) }
run("member? D") { xs.member?(D) }
run("include? absent") { xs.include?(S) }
run("include? same identity") { [C, N].include?(N) }
run("include? other class") { [N].include?(C) }
run("include? truthy own ==") { [S].include?(C) }
run("array ==") { xs == [C, D] }
run("array == other") { xs == [C, S] }
run("delete identity") { y = [C, N]; [y.delete(N), y] }
run("delete absent") { y = [C]; [y.delete(D), y] }
run("assoc identity") { [[N, 1]].assoc(N) }
run("assoc other class") { [[N, 1]].assoc(C) }
run("hash has_value identity") { {a: N}.has_value?(N) }
run("hash has_value other") { {a: N}.has_value?(C) }
run("hash ==") { {a: N} == {a: N} }
klass = Struct.new(:a)
run("struct identity") { klass.new(N) == klass.new(N) }
run("struct member compare") { klass.new(N) == klass.new(C) }
run("direct D == D") { D == D }
run("direct N == N") { N == N }
run("direct N == C") { N == C }
run("direct C == N") { C == N }
run("dynamic include?") { [C, D, N, S].map { |k| [C].include?(k) } }
run("dynamic index") { [C, D, N, S].map { |k| [C, N].index(k) } }
run("equal? identity") { N.equal?(N) }
run("eql? identity") { N.eql?(N) }
