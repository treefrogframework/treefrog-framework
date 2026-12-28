var cycle2 = require('./cycle2');

exports.name = 'cycle1';
exports.other = function() {
  return cycle2.name + ',' + cycle2.other();
};
