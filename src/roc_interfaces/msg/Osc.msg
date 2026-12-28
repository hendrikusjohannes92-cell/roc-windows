# One Open Sound Control message, for messages that fit no other type.
#
# "roc osc" publishes this when an OSC message mixes numbers and texts, and
# turns it back into the same OSC message on the way out.
#
# types has one letter per argument, in order:
#   i   a whole number, the next entry of numbers
#   f   a number, the next entry of numbers
#   s   a text, the next entry of strings

string address      # the OSC address; empty means the name of the topic
string types
float64[] numbers
string[] strings
