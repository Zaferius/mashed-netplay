//! Room settings live in the console. The authoritative game resolves the
//! selected setup index against its own tables and publishes the native setup.
use serde::Serialize;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize)]
pub struct RaceOptions {
    pub index: u8,
    pub powerups: u8,
    pub length: u8,
    pub markers: u8,
    pub vehicle: u8,
}

impl RaceOptions {
    pub fn parse(command: &str) -> Option<Self> {
        let mut words = command.strip_prefix("configure ")?.split_ascii_whitespace();
        let [index, powerups, length, markers, vehicle] =
            std::array::from_fn(|_| words.next().and_then(|word| word.parse::<u8>().ok()));
        let (index, powerups, length, markers, vehicle) =
            (index?, powerups?, length?, markers?, vehicle?);
        if words.next().is_some()
            || index >= 45
            || powerups >= 3
            || length >= 3
            || markers > 1
            || vehicle >= 4
        {
            return None;
        }
        Some(Self {
            index,
            powerups,
            length,
            markers,
            vehicle,
        })
    }
}

#[derive(Clone, Copy, Debug, Serialize)]
pub struct Match {
    pub id: u32,
    pub options: RaceOptions,
    pub guest_vehicles: [u8; 3],
}

impl Match {
    pub fn environment(&self, drivers: u8) -> String {
        let o = self.options;
        let guests = if drivers == 2 { 1 } else { 3 };
        let mut settings = format!(
            "{},{},{},{},{}",
            o.index, o.powerups, o.length, o.markers, o.vehicle
        );
        for vehicle in &self.guest_vehicles[..guests] {
            settings.push_str(&format!(",{vehicle}"));
        }
        settings
    }

    pub fn matches_setup(&self, packet: &[u8], drivers: u8) -> bool {
        let o = self.options;
        let guests = if drivers == 2 { 1 } else { 3 };
        packet[18] == o.index
            && packet[20..25] == [o.index % 15, o.powerups, o.length, o.markers, o.vehicle]
            && packet[25..25 + guests] == self.guest_vehicles[..guests]
    }
}

#[derive(Debug, Default, Serialize)]
pub struct Lobby {
    pub options: Option<RaceOptions>,
    pub revision: u32,
    pub current_match: Option<Match>,
    completed: u32,
}

impl Lobby {
    pub fn configure(&mut self, options: RaceOptions) {
        self.options = Some(options);
        self.revision = self.revision.wrapping_add(1);
    }

    pub fn begin(&mut self, guest_vehicles: [u8; 3]) -> Option<Match> {
        if self.current_match.is_some() {
            return None;
        }
        let race = Match {
            id: self.completed.checked_add(1)?,
            options: self.options?,
            guest_vehicles,
        };
        self.current_match = Some(race);
        Some(race)
    }

    pub fn finish(&mut self) -> bool {
        if let Some(race) = self.current_match.take() {
            self.completed = race.id;
            self.revision = self.revision.wrapping_add(1);
            true
        } else {
            false
        }
    }
}
