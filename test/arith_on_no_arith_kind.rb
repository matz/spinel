# spinel: int64
# +, -, * and / on an Exception, a Range, a Regexp or a Proc raise NoMethodError
# where the call runs, whatever the operand; nothing is refused where it does not.
e = StandardError.new("m")
p(e * 1.0) if ARGV.size > 99
p(e * 1) if ARGV.size > 99
r = 1..2
p(r - 1.0) if ARGV.size > 99
p(r - 1) if ARGV.size > 99
re = /x/
pr = -> { 1 }
[[e, :*, 2.0], [r, :-, 1.0], [re, :/, 2.0], [pr, :+, 1], [r, :*, 3]].each_with_index do |(v, op, x), i|
  begin
    case i
    when 0 then e * x
    when 1 then r - x
    when 2 then re / x
    when 3 then pr + x
    else r * x
    end
  rescue NoMethodError => err
    p [err.name, err.message]
  end
end
p :done
a = [Rational(1, 2), 2**70, 3, 1.5, nil, "s", Time.at(0), /r/]
a.each { |x| begin; p x / 2; rescue NoMethodError => e; p e.message; end }
