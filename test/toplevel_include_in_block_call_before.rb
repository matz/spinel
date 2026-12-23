module H; def hello = "hello"; end
puts (hello rescue "none")
1.times { include H }
puts hello
