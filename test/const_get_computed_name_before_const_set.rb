# const_get / const_defined? of a computed name, with a constant the program
# sets later (const_set): the table the call reads holds the constants
# defined when it runs, so an unrelated later one neither raises nor shows.
module Inner
  UU = 7
  ZZ = 8
end
names = ["UU", "ZZ", "YY", "QQ", "zz"]
names << "UU" if ARGV.size > 99
names.each do |n|
  begin
    p Inner.const_get(n)
  rescue NameError => e
    p e.message
  end
  begin
    p Inner.const_defined?(n)
  rescue NameError => e
    p e.message
  end
end
Inner.const_set(:YY, 9)
p Inner::YY
p Inner.const_get(names[2])
p Inner.const_defined?(names[2])
