# Array#zip with a block that arrives through a forwarded block parameter
# (`&`, `&b`) yields each tuple to it, as a literal block gets them: a
# library's key object forwards its caller's block to the Array it stands
# for (`EMPTY.zip(other.to_a, &)`). Left in its &-form, no emitter took the
# call and it raised NoMethodError where a block was given; without a block
# zip answered the tuples all along. (A fresh `[]` literal as the receiver
# with a Proc argument is a gap of its own, with a literal block too.)
EMPTY = [].freeze
class K1; def zip(other, &) = EMPTY.zip(other.to_a, &); end
class K2; def zip(other) = EMPTY.zip(other.to_a); end
class K4; def zip(other, &) = EMPTY.zip([1, 2], &); end
class K5; def zip(other, &b) = EMPTY.zip(other.to_a, &b); end
class K6; def zip(other, &) = %w[a b].zip(other.to_a, &); end
class K7; def zip(a, b, &) = [1, 2, 3].zip(a, b, &); end
p K2.new.zip([1, 2]), K4.new.zip([1, 2]), K5.new.zip([1, 2]), K6.new.zip([1, 2]), K1.new.zip([1, 2])
K6.new.zip([1, 2]) { |a, b| p [a, b] }
p K6.new.zip([1, 2]) { |pair| p pair }
K1.new.zip([1, 2]) { |a, b| p [a, b] }
K5.new.zip([1, 2]) { |a, b| p [a, b] }
K7.new.zip(%w[x y], [:p, :q, :r]) { |a, b, c| p [a, b, c] }
pr = proc { |a, b| p [:pr, a, b] }
K6.new.zip([1, 2], &pr)
K7.new.zip(%w[x y], [:p, :q, :r], &pr)
