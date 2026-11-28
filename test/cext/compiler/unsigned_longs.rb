# frozen_string_literal: true
require_relative 'unsigned_longs'
[0, 1, 2**63 - 1, 2**63, 2**64 - 1, -1, -(2**63), 2**64, -(2**63) - 1, 2**70, 1.0e19, 2.0**64, -1.0e19, -1.5].each do |n|
  [:ulong, :ull].each do |m|
    begin
      p [m, n, Ulongs.public_send(m, n)]
    rescue RangeError, TypeError => e
      p [m, n, e.class, e.message]
    end
  end
end
