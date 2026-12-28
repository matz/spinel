# A class's own `==` answers what its method returns, nil included; only a
# search or `!=` asks its truth.  The method runs once even when its value is
# nil, and the call compiles under both integer overflow modes.
$d = 0
class C; end
class N
  def self.==(o)
    $d += 1
    nil
  end
end
class F
  def self.==(o)
    $d += 1
    false
  end
end
class S
  def self.==(o)
    $d += 1
    :sym
  end
end
class T
  def self.==(o)
    $d += 1
    "text"
  end
end
class EqlNil
  def self.eql?(o)
    $d += 1
    nil
  end
end

def run(label)
  $d = 0
  r = yield
  p [label, r, $d]
end

run("N == N") { N == N }
run("N == C") { N == C }
run("C == N") { C == N }
run("F == F") { F == F }
run("S == S") { S == S }
run("T == T") { T == T }
run("N != N") { N != N }
run("N != C") { N != C }
run("C != N") { C != N }
run("F != F") { F != F }
run("S != S") { S != S }
run("T != T") { T != T }
run("var N == N") { x = N; x == N }
run("var N != N") { x = N; x != N }
run("arg N == N") { ->(a, b) { a == b }.call(N, N) }
run("arg N != N") { ->(a, b) { a != b }.call(N, N) }
run("arg T == T") { ->(a, b) { a == b }.call(T, T) }
run("each N,F,S,T ==") { [N, F, S, T].map { |k| k == k } }
run("each N,F,T !=") { [N, F, T].map { |k| k != k } }
run("search identity") { [N].include?(N) }
run("search other") { [N].include?(C) }
run("search truthy") { [S].include?(C) }
run("search falsey") { [F].include?(C) }
run("if N == N") { r = []; if N == N; r << :t; else; r << :f; end; [r, $d] }
run("if N != N") { r = []; if N != N; r << :t; else; r << :f; end; [r, $d] }
run("assigned nil") { $d = 0; x = N == N; [x, $d] }
p [D = N, D.equal?(D)]
p [N.eql?(N), $d]
run("eql? nil") { EqlNil.eql?(EqlNil) }
run("include? after eql?") { [EqlNil].include?(EqlNil) }
p [C == C, C != C]
