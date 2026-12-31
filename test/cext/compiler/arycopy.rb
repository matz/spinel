require_relative "arycopy"
p AryCopy.copy([])
item = [42]
original = [item, nil, :last].freeze
copy = AryCopy.copy(original)
p copy, copy.frozen?, copy.equal?(original), copy.first.equal?(item)
copy << 4
p original, copy
pair = AryCopy.pair(:key, copy)
p pair, pair.frozen?, pair.last.equal?(copy)
p AryCopy.pair(nil, false)
