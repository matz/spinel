require "date"

class Time
  alias_method :old_year, :year
  alias_method :plus_y, :+
  alias_method :old_to_i, :to_i
  alias_method :old_strftime, :strftime
end

class Date
  alias_method :old_year, :year
end

class Own
  def old_year = :own
  def plus_y(o) = :own_plus
  def old_to_i = :own_i
end

k = ARGV.size
x = [Time.at(10).utc, 5, Own.new][k]
p x.old_year, x.plus_y(1).class, x.old_to_i, x.old_strftime("%Y")

y = [Date.new(2020, 1, 1), 5][k]
p y.old_year

z = [Own.new, Time.at(10).utc][k]
p z.old_year, z.plus_y(2), z.old_to_i

w = [Own.new, Time.at(10).utc][k + 1]
p w.old_year, w.plus_y(2).class, w.old_to_i, w.old_strftime("%Y")

t = Time.at(10).utc
p t.old_year, t.plus_y(1).class, t.old_to_i
