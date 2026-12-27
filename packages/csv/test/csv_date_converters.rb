# With `require "date"`, the :date and :date_time converters, and :all which
# holds the latter, build a Date or a DateTime from a field that looks like one.
require "csv"
require "date"

src = "2020-01-02,2020-01-02T03:04:05,2020-13-45,Jan 5 2021,5,x\n"
CSV.parse(src, converters: :date).first.each { |f| puts "#{f.class} #{f}" }
CSV.parse(src, converters: :date_time).first.each { |f| puts "#{f.class} #{f}" }
CSV.parse(src, converters: :all).first.each { |f| puts "#{f.class} #{f}" }
CSV.parse("d,n\n2020-01-02,1\n", headers: true, converters: [:date, :integer]) { |r| puts r["d"] + r["n"] }
