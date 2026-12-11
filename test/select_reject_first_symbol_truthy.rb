# A select / reject block whose value is a Symbol keeps (or drops) every
# element: the first Symbol of the program is id 0, and the kept-element
# test read that 0 as C false.
FIRST = :first_sym

p [1, 2].select { :first_sym }
p %w[a b].reject { :first_sym }
p (1..3).select { :first_sym }
p [1, 2].each_slice(1).select { :first_sym }
p [1.5].filter { |x| :first_sym }
p [:a, :b].find_all { :first_sym }
p (1..3).reject { |x| x > 1 ? :first_sym : nil }
p [1, 2].select { |x| x > 1 ? :other : :first_sym }
