def greet = :top
module M; def greet = :m; end
extend M
p greet
p method(:greet).call
