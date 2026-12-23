# a loop whose value is read cannot be taken out
r = class B < String
  %w[zork].each do |m|
    if m.respond_to?(m)
      class_eval "def #{m}_x = 1"
    end
  end
end
p r
