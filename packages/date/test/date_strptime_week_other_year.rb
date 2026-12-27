# A %U or %W week whose day falls in another year is an invalid date.
require "date"

def try(str, fmt)
  puts "#{str} #{fmt}: #{Date.strptime(str, fmt)} #{DateTime.strptime(str, fmt).to_date}"
rescue Date::Error => e
  puts "#{str} #{fmt}: #{e.message}"
end

[1582, 1583, 2000, 2001, 2007, 2012, 2023, 2024].each do |y|
  [0, 1, 52, 53].each do |w|
    [0, 1, 6].each do |wd|
      try("#{y} #{w} #{wd}", "%Y %U %w")
      try("#{y} #{w} #{wd}", "%Y %W %w")
    end
  end
  try("#{y} 0", "%Y %U")
  try("#{y} 53", "%Y %W")
end
