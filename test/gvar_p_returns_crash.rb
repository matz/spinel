def show
  p $count
end
class A; show; end
puts "mid"
$count = 5
puts "after"
