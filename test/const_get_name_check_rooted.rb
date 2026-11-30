# spinel: gc-stress
# A const_get with a computed name checks the name's first character
# against "A".."Z" before it looks the constant up. The character is a new
# String, and nothing the check builds may collect it while the check reads
# it: the bounds and the NameError messages' heads are frozen literals, as
# the program's own are. Run beside allocations (a parser's table built on
# first use, a Hash#fetch default and block) at every collection.
module P
  ALPHA = "a-zA-Z"
  ALNUM = "a-zA-Z\\d"
  NUM = 42
end

class Parser
  def initialize
    @pattern = nil
  end

  def pattern
    @pattern = build if @pattern.nil?
    @pattern
  end

  def build
    h = {}
    8.times { |i| h["k#{i}"] = "v" * i }
    { ESC: h["k3"] }
  end

  def check(c)
    P.const_get(c) == pattern.fetch(c, P.const_get(c))
  end
end

%i[ALPHA ALNUM].each do |c|
  p [c, P.const_get(c) == Parser.new.pattern.fetch(c, P.const_get(c))]
end
pr = Parser.new
%i[ALPHA ALNUM].each { |c| p [c, pr.check(c), pr.pattern.fetch(c) { P.const_get(c) }] }
p %i[ALPHA NUM].map { |c| P.const_get(c) }
p P.const_get("ALNUM").size

%i[ALPHA BETA lower].each do |c|
  begin
    p P.const_get(c)
  rescue NameError => e
    p [e.class, e.message]
  end
end

f = ->(c) { P.const_get(c) * 2 }
p f.(:ALPHA)
