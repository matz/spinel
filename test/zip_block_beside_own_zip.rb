# zip's block spreads the pair where the program has a zip of its own that runs no block
class Object; def zip(*a, &b) = :own; end
def v(x) = x
v("s")
begin; v([1]).zip([7]) { |a, b| p [a, b] }; end
begin; v([1]).zip([7]) { |a, b = 0| p [a, b] }; end
begin; v([1]).zip([7]) { |a| p [a] }; end
begin; v([1]).zip([7]) { |a, b = 0, c = 1| p [a, b, c] }; end
begin; v([1]).zip([7]) { |a = 0, b = 2| p [a, b] }; end
begin; v([1]).zip([7]) { |a = 0| p [a] }; end
begin; v([1]).zip([7]) { |a, *b| p [a, b] }; end
begin; v([1]).zip([7]) { |a,| p [a] }; end
begin; v([1]).zip([7]) { |a = 9, *b| p [a, b] }; end
begin; v([1]).zip([7]) { |*a, b| p [a, b] }; end
begin; v([1]).zip([7]) { |a = 5, b| p [a, b] }; end
begin; v([1]).zip([7]) { |(a, c), b = 0| p [a, c, b] }; end
