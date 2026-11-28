# frozen_string_literal: true
require_relative 'st_hashes'

StHashes.hashes("roundhouse spinel!".b, 0).each { |h| puts format("%016x", h) }
StHashes.hashes("\xff\x00\x80abcdefgh".b, 0x1e3779b97f4a7c15).each { |h| puts format("%016x", h) }
