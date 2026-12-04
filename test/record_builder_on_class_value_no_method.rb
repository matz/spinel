# Data.define on a Class value that may be Data: where the value is another
# class and no class of the program defines `define`, the call raises
# NoMethodError when it runs, as in CRuby, rather than being refused.
def id(v) = v
p id(Data).define(:a, :b).new(a: 1, b: 2).b
[Data, Integer].each do |k|
  begin
    p id(k).define(:a).members
  rescue NoMethodError => e
    p e.message
  end
end
