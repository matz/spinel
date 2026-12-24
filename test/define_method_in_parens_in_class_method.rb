# A define_method in parentheses, alone or as a branch of a conditional in
# parentheses, in a class method's body defines the method when it runs.
class Report
  def self.add_shout!
    (define_method(:shout) { |s| s.upcase })
  end

  def self.add_quiet!(on)
    (on ? (define_method(:quiet) { |s| s.downcase }) : nil)
  end

  def self.add_loud!(on)
    (on ? nil : (define_singleton_method(:loud) { "LOUD" }))
    :done
  end
end
Report.add_shout!
puts Report.new.shout("hi")
Report.add_quiet!(ARGV.size > 99)
p Report.new.respond_to?(:quiet)
Report.add_quiet!(ARGV.size < 99)
puts Report.new.quiet("HI")
p Report.respond_to?(:loud)
p Report.add_loud!(false)
puts Report.loud
