require_relative "aryview"
p AryView.copy([])
p AryView.copy([1, 2, 3])
s = "shared"
copy = AryView.copy([nil, false, :a, s, [4], s].freeze)
p copy
p copy[3].equal?(copy[5])
p AryView.replace(["before"], "after")
