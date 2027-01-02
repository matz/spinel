require_relative "hashupdate"

target = Hash.new(42)
target[:a] = nil
target[:b] = false
source = { a: "new", b: 2, c: 3 }
p HashUpdate.update(target, source).equal?(target)
p target, source, target[:missing]
p HashUpdate.replace(target, { b: nil, d: 4 })
same = { x: 1 }
p HashUpdate.update(same, same)
begin
  HashUpdate.update({}.freeze, {})
rescue FrozenError => e
  p e.class
end
