# spinel: int64
# A Time whose year is past a C int (struct tm's tm_year) answers its civil
# date, as CRuby does, rather than a zeroed one.
[67768036191676799, 67768036191676800, 2**60, -2**60, 2**62, -2**62].each do |v|
  t = Time.at(v).utc
  puts "#{t} #{t.year} #{t.month} #{t.day} #{t.hour} #{t.wday} #{t.yday}"
  p t
  puts t.iso8601
  puts t.strftime("%Y %C %y %F %D %c %v %G %g %V %U %W %j %a")
  o = Time.at(v, in: "+09:00")
  puts o, o.year
  puts Time.at(v).localtime("-03:30")
end
