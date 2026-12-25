x = +"a"
y = x.then { |q| q }
y << "!"
p x
z = x.tap { |q| }
z << "?"
p x
