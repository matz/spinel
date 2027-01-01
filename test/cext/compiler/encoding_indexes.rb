require_relative "encoding_indexes"

p EncodingIndexes.indexes

texts = ["", "".b, "a", "a".b, "日", "\xff".b]
texts.each { |a| p texts.map { |b| EncodingIndexes.compatible(a, b)&.name } }
p EncodingIndexes.compatible(:plain, :word)&.name
p EncodingIndexes.compatible(1, "a")
p EncodingIndexes.check("a", "\xff".b).name
[["日", "\xff".b], ["\xff".b, "日"], [/日/, "\xff".b], ["\xff".b, :日]].each do |a, b|
  EncodingIndexes.check(a, b)
rescue StandardError => e
  p [e.class, e.message]
end
