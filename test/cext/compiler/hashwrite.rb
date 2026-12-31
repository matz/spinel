require_relative "hashwrite"
counts = {"a" => 1}
p HashWrite.put("b", 2) { counts }
p counts
p HashWrite.put("a", 3) { counts }
p counts
p HashWrite.clear { counts }.equal?(counts)
p counts
words = {"a" => "b"}
HashWrite.put("k", "v") { words }
p words
numbers = {1 => 2}
HashWrite.put(3, 4) { numbers }
p numbers
labels = {a: 1}
HashWrite.put(:k, 2) { labels }
p labels
begin
  HashWrite.put("b", 2) { {"a" => 1}.freeze }
rescue FrozenError => e
  p e.class
end
begin
  HashWrite.clear { {a: 1}.freeze }
rescue FrozenError => e
  p e.class
end
