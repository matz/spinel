# A reopened Array, Hash or String with a def under a run-time
# condition that did not run: the call with a block reaches the
# builtin, and the builtin gets the caller's block.
class Array
  if ARGV.size > 3
    def index = :own
    def map = :own
    def select = :own
    def find_index = :own
  end
end
class Hash
  if ARGV.size > 3
    def each_pair = :own
  end
end
class String
  if ARGV.size > 3
    def each_char = :own
  end
end
p [1, 2, 3].index { _1 == 2 }
p [1, 2, 3].map { _1 * 2 }
p [1, 2, 3].select { _1 > 1 }
p [1, 2, 3].find_index { _1 == 3 }
p [1, 2, 3].map.class
pr = proc { _1 + 10 }
p [1, 2].map(&pr)
p({a: 1, b: 2}.each_pair { |k, v| p [k, v] })
r = []
"ab".each_char { r << _1 }
p r
def tw(a) = a.map { _1 * 3 }
p tw([1, 2])
class Sub < Array; end
p Sub.new([4, 5]).index { _1 == 5 }
