# A file with no place that spinel refuses, which no such file requires.
module Words
  def self.join(list) = "#{File.basename(__FILE__)}: #{list.join('-')}"
end
