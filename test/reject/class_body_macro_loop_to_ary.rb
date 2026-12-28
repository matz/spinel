# A block of two parameters asks each element of the list for to_ary, which the
# program defines for a Symbol: the names the loop gives are not decided.
class Symbol
  def to_ary = [:renamed, 99]
end

class Job
  def self.make(*rows)
    rows.each { |name, value| define_method(name) { value } }
  end

  make :original
end

p Job.new.renamed
