# Time.local and Time.utc with the ten values of Time#to_a: the fraction of the second stays.
[3, 3.5, Rational(123_456_789, 1_000_000_000), "4", 0].each do |sec|
  [:local, :utc, :gm, :mktime].each do |name|
    t = Time.public_send(name, sec, 5, 6, 7, 8, 2001, nil, nil, false, nil)
    p [name, t.sec, t.nsec, t.subsec, t.min, t.hour, t.day, t.month, t.year]
  end
end
p Time.utc(*Time.utc(2001, 2, 3, 4, 5, 6).to_a)
