# The later value calls the program before either key is inserted.
class Array
  def [](i)
    $key.replace("b")
    2
  end
end
$key = "a".dup
a = [1]
p({$key => 1, "z" => a[0]})
