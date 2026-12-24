require "ostruct"
[OpenStruct.new(empty?: 9, count: 4, join: "j", to_i: 5), [3, 1, 2]].each do |x|
  p x.empty?
  p x.count
  p x.join rescue p :err
  p x.to_i rescue p :nm
end
[OpenStruct.new(even?: :member), 4].each { |x| p x.even? }
