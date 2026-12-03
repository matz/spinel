# Array#== asks an object only whether it answers to_ary, as CRuby's does,
# then asks it for ==: a to_ary that needs an argument is not called, so the
# comparison is false, not its ArgumentError.
class Req
  def to_ary(x); [x]; end
end
class Opt
  def to_ary(x = 7); [x]; end
end
class Plain; end
def cmp(o)
  [[1] == o, [1] != o, o == [1], [1].eql?(o), [[1]].include?(o)]
end
[Req.new, Opt.new, Plain.new, [7]].each do |o|
  begin
    p cmp(o)
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
