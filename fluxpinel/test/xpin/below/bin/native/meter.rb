# The native part of the project.
class Meter
  def feed(values)
    sum = 0
    values.each { |v| sum += v }
    "meter=#{sum}"
  end
end
