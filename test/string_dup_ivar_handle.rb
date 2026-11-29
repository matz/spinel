# String#dup and #clone into a handle slot keep independent bytes, frozen
# state and instance variables once builtin instance variables are active.
"marker".dup.instance_variable_set(:@marker, true)

class Settings
  WORDS = "first second".split(" ")
  def keys
    copies = [""]
    copies.delete_at(0)
    i = 0
    while i < WORDS.length
      copies.push(WORDS[i].dup)
      i += 1
    end
    copies
  end
end
keys = Settings.new.keys
keys.first << " copy"
p keys, Settings::WORDS

s = (+"a\x00b").b
s.instance_variable_set(:@tag, "orig")
s.freeze
clones = [s.clone, s.dup, s.clone(freeze: false), s.dup.clone(freeze: true), (+"").dup]
clones[1] << "!"
clones[1].instance_variable_set(:@tag, "copy")
clones[2] << "?"
clones[4] << "e"
p clones.map { |x| [x, x.encoding.name, x.frozen?, x.instance_variable_get(:@tag)] }
h = { "k" => +"" }
h["k"] = s.dup
h["k"] << "h"
p [s, s.instance_variable_get(:@tag), h["k"], h["k"].instance_variable_get(:@tag)]
