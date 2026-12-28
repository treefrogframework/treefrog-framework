var cycle1 = require('./cycle1');

exports.name = 'cycle2';
exports.other = function() {
  return cycle1.name;
};
