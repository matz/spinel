# const_get by a run-time name that only another module nests goes to the
# const_missing of the class it is asked on.
class Fallback
  def self.const_missing(name) = [:missing, name]
end

class Holder < Fallback
  class Item; end
end

module Other
  class Item; end
  class Extra; end
end

def get(k, name) = k.const_get(name)

def item = :Item

[Fallback, Holder, Other].each do |k|
  p k.const_get(item), k.const_get("#{item}"), k.const_get([:Item, "Nope"][ARGV.size])
rescue NameError => e
  puts e.message
end
runs = []
p Fallback.itself.const_get((runs << 1; "Extra")), runs.size
p [Fallback, Holder].map { |k| k.const_get(item, true) }

[Fallback, Holder, Other, String].each do |k|
  [:Item, "Extra", :Nope].each do |name|
    p get(k, name)
  rescue NameError => e
    puts e.message
  end
end
