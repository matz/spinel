x = "old"
show = -> { p x }
x = (+"new").tap { |t| show.call }
p x
