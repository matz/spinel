# a local time that comes two times when summer time ends
ENV["TZ"] = "US/Eastern"
p Time.local(0, 0, 1, 30, 10, 2005, 0, 0, true, 0), Time.local(0, 0, 1, 30, 10, 2005, 0, 0, false, 0)
p Time.local(0, 0, 1, 30, 10, 2005, 0, 0, true, 0) < Time.local(0, 0, 1, 30, 10, 2005, 0, 0, false, 0)
p Time.local(0, 30, 2, 30, 10, 2005, 0, 0, false, 0), Time.local(0, 0, 12, 1, 7, 2005, 0, 0, false, 0), Time.local(0, 0, 12, 1, 1, 2005, 0, 0, true, 0)
ENV["TZ"] = "Australia/Lord_Howe"
p Time.local(0, 45, 1, 27, 3, 2005, 0, 0, true, 0), Time.local(0, 45, 1, 27, 3, 2005, 0, 0, false, 0)
ENV["TZ"]="US/Eastern"
p Time.local(2005,10,30,1), Time.new(2005,10,30,1,30), Time.local(2005,10,30,0,59)+61, Time.local(2005,10,30,2), Time.local(2005,4,3,2,30), Time.local(2005,7,1)
ENV["TZ"]="Europe/Moscow"
p Time.local(2014,10,26,1), Time.local(2014,10,26,0,59)
ENV["TZ"]="Australia/Lord_Howe"
p Time.local(2005,3,27,1,45), Time.local(2005,3,27,1,15)
p Time.local(0,45,1,27,3,2005,0,0,true,0)
ENV["TZ"]="UTC"; p Time.local(2005,10,30,1)

# isdst picks one of the two times, whatever the zone calls summer time
ENV["TZ"] = "US/Eastern"
p Time.local(0, 0, 1, 30, 10, 2005, nil, nil, true, nil), Time.local(0, 0, 1, 30, 10, 2005, nil, nil, false, nil), Time.local(0, 0, 1, 30, 10, 2005, nil, nil, 1, nil), Time.local(0, 0, 1, 30, 10, 2005, nil, nil, nil, nil)
p Time.local(0, 30, 2, 3, 4, 2005, nil, nil, true, nil), Time.local(0, 0, 12, 1, 7, 2005, nil, nil, false, nil), Time.mktime(0, 0, 12, 1, 1, 2005, nil, nil, true, nil), Time.gm(0, 0, 1, 30, 10, 2005, nil, nil, true, nil)
ENV["TZ"] = "America/Caracas"
p Time.local(0, 30, 2, 9, 12, 2007, nil, nil, true, nil), Time.local(0, 30, 2, 9, 12, 2007, nil, nil, false, nil), Time.local(2007, 12, 9, 2, 30)
ENV["TZ"] = "IST-1GMT0,M10.5.0,M3.5.0/1"
p Time.local(0, 30, 1, 25, 10, 2020, nil, nil, true, nil), Time.local(0, 30, 1, 25, 10, 2020, nil, nil, false, nil)
ENV["TZ"] = "Australia/Lord_Howe"
p Time.local(0, 45, 1, 27, 3, 2005, 0, 0, true, 0), Time.local(0, 45, 1, 27, 3, 2005, 0, 0, false, 0)
ENV["TZ"] = "EST5EDT,M4.1.0,M10.5.0"
p Time.local(*[0, 0, 1, 30, 10, 2005, nil, nil, true, nil]), Time.local(*[0, 0, 1, 30, 10, 2005, nil, nil, false, nil])
p Time.mktime(*[0.5, 0, 1, 30, 10, 2005, nil, nil, true, nil]).usec, Time.gm(*[0, 0, 1, 30, 10, 2005, nil, nil, true, nil])
