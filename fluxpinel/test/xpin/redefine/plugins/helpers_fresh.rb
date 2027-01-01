module Fresh
  def thrice = n * 3
end
module Behind
  def twice = 0
  def four = n * 4
end
Low.helpers(Fresh)
Acc.helpers(Behind)
p Low.new(1).thrice, Low.new(1).twice, Low.new(1).four
