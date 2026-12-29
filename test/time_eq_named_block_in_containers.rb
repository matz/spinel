# Time#== with a named block parameter runs inside containers.
class Time
  def ==(o, &block)
    block ? block.call : o.is_a?(Time) && year == o.year
  end
end

a = Time.utc(2020, 1, 1)
b = Time.utc(2020, 6, 1)
c = Time.utc(2021, 1, 1)

p a == b
p a == c
p [a] == [b]
p [a] == [c]
p [a, 1] == [b, 1]
p [a].include?(b)
p [a].include?(c)
p ({ k: a } == { k: b })
p ({ k: a } == { k: c })
