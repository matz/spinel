class Shape; def area = 0; end
class Square < Shape; def area = 4; end
class Circle < Shape; def area = 3; end
shapes = []
shapes.concat([Square.new])
[Circle.new, shapes[0]].each { |s| p s.area }
