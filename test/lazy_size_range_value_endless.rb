# Enumerator::Lazy#size of a Range value (not a literal at the call) that
# may be endless: Infinity when it is, its length otherwise.
p (begin; (1..); ensure; nil; end).lazy.size
p (begin; (1..4); ensure; nil; end).lazy.size
p (begin; (1...4); ensure; nil; end).lazy.size
p (begin; (1..); ensure; nil; end).lazy.take(3).size
p (begin; (1..); ensure; nil; end).lazy.map { _1 }.size
p (begin; (2..9); ensure; nil; end).lazy.drop(3).size
p (1..).lazy.size
p ((1..5)).lazy.size
