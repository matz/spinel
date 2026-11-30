# case/in against a Hash pattern whose deconstruct_keys may answer nil
# beside its Hash reads the Hash out of the boxed answer.
class Qt; def deconstruct_keys(k) = ({x: 1} if ARGV.empty?); end
r = case Qt.new
    in {x:} then x
    end
p r
class Qu; def deconstruct_keys(k) = (ARGV.empty? ? {y: 2} : nil); end
case Qu.new
in {y: Integer => v} then p v
end
