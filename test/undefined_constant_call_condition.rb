# A constant the program never defines, read or called on in a condition: the
# NameError comes first. It was refused as a condition of no known type.
def side(a) = (puts "side #{a}"; a)
def t1 = (Gone.accept(side(1)) ? "y" : "n")
def t2 = Gone.new.run { |x| x }.ok? ? 1 : 2
def t3 = (return 5 if Gone::Deep.new(3).then { it }; 6)
def t4 = (until Gone.done? do puts "no" end; 1)
def t5 = (Gone&.accept(1) || "z")
def t6 = [1, 2].select { |x| Gone.accept(x) }
def t7 = (case when Gone.accept(1) then 1 else 2 end)
%i[t1 t2 t3 t4 t5 t6 t7].each do |m|
  p send(m)
rescue NameError => e
  puts "#{m} #{e.message}"
end
def t8 = (if Gone then 1 else 2 end)
def t9 = (case when Gone then 1 else 2 end)
def t10(on) = (return "unread" unless on; Gone.ok? ? 1 : 2)
[-> { t8 }, -> { t9 }, -> { t10(true) }].each do |f|
  p f.call
rescue NameError => e
  puts e.message
end
puts t10(false)
