# spinel: int64
ENV["TZ"] = "America/New_York"
puts Time.at(-62135596800).to_s
puts Time.at(-2**40).to_s
