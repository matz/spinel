# mod.const_get(:Widget) with a receiver known only at run time, where
# Widget names a class in each of two modules: the `new` it feeds can build
# either, with or without arguments, and a module without one raises.
module Admin
  class Widget
    def initialize(n, tag = "a") = (@n = n; @tag = tag)
    def who = "Admin::Widget #{@n} #{@tag}"
  end
end
module Shop
  class Widget
    def initialize(n, tag = "s") = (@n = n; @tag = tag)
    def who = "Shop::Widget #{@n} #{@tag}"
  end
end
module Plain
end

def widget(mod) = mod.const_get(:Widget)
def named(mod) = mod.const_get("Widget")

[Admin, Shop, Plain].each_with_index do |mod, i|
  begin
    puts widget(mod).new(i).who
    puts named(mod).new(i, "x").who
  rescue NameError => e
    puts "NameError: #{e.message}"
  end
end
